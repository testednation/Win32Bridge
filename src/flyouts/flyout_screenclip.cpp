#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace w32b {

namespace {

// ============================================================================
// Pure Win32 GDI Annotation Editor (Pen, Highlighter, Arrow, Rect, Redact, Undo)
// ============================================================================

enum class ToolKind {
    Pen = 0,
    Highlight = 1,
    Arrow = 2,
    Rect = 3,
    Redact = 4,
};

struct DrawOp {
    ToolKind tool = ToolKind::Pen;
    COLORREF color = RGB(220, 28, 28);
    int width = 3;
    std::vector<POINT> pts; // Pen/Highlight polyline, or [start, end] for Arrow/Rect/Redact
};

enum AnnotCtrl {
    ID_AN_PEN = 7301,
    ID_AN_HI = 7302,
    ID_AN_ARROW = 7303,
    ID_AN_RECT = 7304,
    ID_AN_REDACT = 7305,
    ID_AN_UNDO = 7306,
    ID_AN_COPY = 7307,
    ID_AN_SAVE = 7308,
};

constexpr int kToolbarH = 48;

bool save_hbitmap_bmp_gdi(HBITMAP hbmp, const std::wstring& path) {
    BITMAP bm = {};
    if (!GetObjectW(hbmp, sizeof(bm), &bm)) return false;

    BITMAPINFOHEADER bih = {};
    bih.biSize = sizeof(bih);
    bih.biWidth = bm.bmWidth;
    bih.biHeight = bm.bmHeight;
    bih.biPlanes = 1;
    bih.biBitCount = 24;
    bih.biCompression = BI_RGB;
    DWORD stride = ((static_cast<DWORD>(bm.bmWidth) * 3 + 3) & ~3u);
    DWORD img_bytes = stride * static_cast<DWORD>(bm.bmHeight);
    std::vector<BYTE> pixels(img_bytes);

    HDC dc = GetDC(nullptr);
    BITMAPINFO bi = {};
    bi.bmiHeader = bih;
    int got = GetDIBits(dc, hbmp, 0, static_cast<UINT>(bm.bmHeight), pixels.data(), &bi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, dc);
    if (!got) return false;

    BITMAPFILEHEADER bfh = {};
    bfh.bfType = 0x4D42; // "BM"
    bfh.bfOffBits = sizeof(bfh) + sizeof(bih);
    bfh.bfSize = bfh.bfOffBits + img_bytes;

    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(hf, &bfh, sizeof(bfh), &wr, nullptr) &&
              WriteFile(hf, &bih, sizeof(bih), &wr, nullptr) &&
              WriteFile(hf, pixels.data(), img_bytes, &wr, nullptr);
    CloseHandle(hf);
    return ok != FALSE;
}

bool save_hbitmap_png_wic(HBITMAP hbmp, const std::wstring& path) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, reinterpret_cast<void**>(&factory))) || !factory) {
        return save_hbitmap_bmp_gdi(hbmp, path);
    }

    bool ok = false;
    IWICBitmap* wic_bmp = nullptr;
    if (SUCCEEDED(factory->CreateBitmapFromHBITMAP(hbmp, nullptr, WICBitmapIgnoreAlpha, &wic_bmp)) && wic_bmp) {
        IWICStream* stream = nullptr;
        if (SUCCEEDED(factory->CreateStream(&stream)) && stream) {
            if (SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) {
                IWICBitmapEncoder* enc = nullptr;
                if (SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && enc) {
                    if (SUCCEEDED(enc->Initialize(stream, WICBitmapEncoderNoCache))) {
                        IWICBitmapFrameEncode* frame = nullptr;
                        if (SUCCEEDED(enc->CreateNewFrame(&frame, nullptr)) && frame) {
                            if (SUCCEEDED(frame->Initialize(nullptr)) &&
                                SUCCEEDED(frame->WriteSource(wic_bmp, nullptr)) &&
                                SUCCEEDED(frame->Commit()) &&
                                SUCCEEDED(enc->Commit())) {
                                ok = true;
                            }
                            frame->Release();
                        }
                    }
                    enc->Release();
                }
            }
            stream->Release();
        }
        wic_bmp->Release();
    }
    factory->Release();
    return ok;
}

void copy_bitmap_to_clipboard(HWND hwnd, HBITMAP hbmp) {
    if (!hbmp) return;
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        HBITMAP clip_copy = static_cast<HBITMAP>(CopyImage(hbmp, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
        if (clip_copy) {
            SetClipboardData(CF_BITMAP, clip_copy);
        }
        CloseClipboard();
    }
}

void draw_op_on_dc(HDC dc, const DrawOp& op, int ox, int oy) {
    if (op.pts.empty()) return;
    if (op.tool == ToolKind::Pen || op.tool == ToolKind::Highlight) {
        int prev_rop = GetROP2(dc);
        if (op.tool == ToolKind::Highlight) SetROP2(dc, R2_MASKPEN);
        HPEN pen = CreatePen(PS_SOLID, op.width, op.color);
        HGDIOBJ old_p = SelectObject(dc, pen);
        MoveToEx(dc, op.pts[0].x + ox, op.pts[0].y + oy, nullptr);
        for (size_t i = 1; i < op.pts.size(); ++i) {
            LineTo(dc, op.pts[i].x + ox, op.pts[i].y + oy);
        }
        SelectObject(dc, old_p);
        DeleteObject(pen);
        if (op.tool == ToolKind::Highlight) SetROP2(dc, prev_rop);
    } else if (op.pts.size() >= 2) {
        POINT a = {op.pts[0].x + ox, op.pts[0].y + oy};
        POINT b = {op.pts[1].x + ox, op.pts[1].y + oy};
        if (op.tool == ToolKind::Rect) {
            HPEN pen = CreatePen(PS_SOLID, op.width, op.color);
            HGDIOBJ old_p = SelectObject(dc, pen);
            HGDIOBJ old_b = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Rectangle(dc, std::min(a.x, b.x), std::min(a.y, b.y),
                      std::max(a.x, b.x), std::max(a.y, b.y));
            SelectObject(dc, old_b);
            SelectObject(dc, old_p);
            DeleteObject(pen);
        } else if (op.tool == ToolKind::Redact) {
            RECT rr = {std::min(a.x, b.x), std::min(a.y, b.y),
                       std::max(a.x, b.x), std::max(a.y, b.y)};
            HBRUSH br = CreateSolidBrush(RGB(12, 12, 12));
            FillRect(dc, &rr, br);
            DeleteObject(br);
        } else if (op.tool == ToolKind::Arrow) {
            HPEN pen = CreatePen(PS_SOLID, op.width, op.color);
            HGDIOBJ old_p = SelectObject(dc, pen);
            MoveToEx(dc, a.x, a.y, nullptr);
            LineTo(dc, b.x, b.y);
            double ang = std::atan2(static_cast<double>(b.y - a.y), static_cast<double>(b.x - a.x));
            double head = 14.0;
            POINT p1 = {b.x - static_cast<LONG>(head * std::cos(ang - 0.5)),
                        b.y - static_cast<LONG>(head * std::sin(ang - 0.5))};
            POINT p2 = {b.x - static_cast<LONG>(head * std::cos(ang + 0.5)),
                        b.y - static_cast<LONG>(head * std::sin(ang + 0.5))};
            MoveToEx(dc, b.x, b.y, nullptr); LineTo(dc, p1.x, p1.y);
            MoveToEx(dc, b.x, b.y, nullptr); LineTo(dc, p2.x, p2.y);
            SelectObject(dc, old_p);
            DeleteObject(pen);
        }
    }
}

struct AnnotState {
    HINSTANCE hInst = nullptr;
    HBITMAP base_bmp = nullptr;
    int img_w = 0;
    int img_h = 0;
    bool dark = false;
    ToolKind active_tool = ToolKind::Pen;
    bool drawing = false;
    DrawOp current_op;
    std::vector<DrawOp> ops;
    HWND tool_btns[5] = {};
    std::wstring status_label = L"Red Pen";
};

HBITMAP render_annotated_bitmap(AnnotState* st) {
    HDC screen = GetDC(nullptr);
    HDC src_dc = CreateCompatibleDC(screen);
    HDC dst_dc = CreateCompatibleDC(screen);
    HBITMAP out_bmp = CreateCompatibleBitmap(screen, st->img_w, st->img_h);
    HGDIOBJ old_src = SelectObject(src_dc, st->base_bmp);
    HGDIOBJ old_dst = SelectObject(dst_dc, out_bmp);

    BitBlt(dst_dc, 0, 0, st->img_w, st->img_h, src_dc, 0, 0, SRCCOPY);
    for (const auto& op : st->ops) {
        draw_op_on_dc(dst_dc, op, 0, 0);
    }

    SelectObject(dst_dc, old_dst);
    SelectObject(src_dc, old_src);
    DeleteDC(dst_dc);
    DeleteDC(src_dc);
    ReleaseDC(nullptr, screen);
    return out_bmp;
}

void update_tool_buttons(AnnotState* st, HWND hwnd) {
    switch (st->active_tool) {
        case ToolKind::Pen:       st->status_label = L"Red Pen"; break;
        case ToolKind::Highlight: st->status_label = L"Highlighter"; break;
        case ToolKind::Arrow:     st->status_label = L"Arrow"; break;
        case ToolKind::Rect:      st->status_label = L"Rectangle"; break;
        case ToolKind::Redact:    st->status_label = L"Redact Box"; break;
    }
    for (int i = 0; i < 5; ++i) {
        if (st->tool_btns[i]) InvalidateRect(st->tool_btns[i], nullptr, FALSE);
    }
    RECT bar = {560, 0, 900, kToolbarH};
    InvalidateRect(hwnd, &bar, FALSE);
}

LRESULT CALLBACK annot_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<AnnotState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<AnnotState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);

            st->tool_btns[0] = CreateWindowExW(0, L"BUTTON", L"Pen",       WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 10,  9, 56, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_PEN), st->hInst, nullptr);
            st->tool_btns[1] = CreateWindowExW(0, L"BUTTON", L"Highlight", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 72,  9, 76, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_HI), st->hInst, nullptr);
            st->tool_btns[2] = CreateWindowExW(0, L"BUTTON", L"Arrow",     WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 154, 9, 60, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_ARROW), st->hInst, nullptr);
            st->tool_btns[3] = CreateWindowExW(0, L"BUTTON", L"Box",       WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 220, 9, 50, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_RECT), st->hInst, nullptr);
            st->tool_btns[4] = CreateWindowExW(0, L"BUTTON", L"Redact",    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 276, 9, 64, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_REDACT), st->hInst, nullptr);
            HWND b6 = CreateWindowExW(0, L"BUTTON", L"Undo",       WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 352, 9, 58, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_UNDO), st->hInst, nullptr);
            HWND b7 = CreateWindowExW(0, L"BUTTON", L"Copy",       WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 416, 9, 60, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_COPY), st->hInst, nullptr);
            HWND b8 = CreateWindowExW(0, L"BUTTON", L"Save PNG...",WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 482, 9, 92, 30, hwnd, reinterpret_cast<HMENU>(ID_AN_SAVE), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->tool_btns[0], L"Freehand red pen for circling or writing notes.");
            add_tooltip(tip, hwnd, st->tool_btns[1], L"Semi-transparent yellow highlighter marker.");
            add_tooltip(tip, hwnd, st->tool_btns[2], L"Drag from start to end to draw a red pointer arrow.");
            add_tooltip(tip, hwnd, st->tool_btns[3], L"Drag to draw a red highlight rectangle.");
            add_tooltip(tip, hwnd, st->tool_btns[4], L"Drag to permanently black out sensitive info (passwords, emails, keys).");
            add_tooltip(tip, hwnd, b6, L"Undo the last annotation stroke (Ctrl+Z).");
            add_tooltip(tip, hwnd, b7, L"Copy the annotated screenshot to the Windows clipboard.");
            add_tooltip(tip, hwnd, b8, L"Save the annotated screenshot as a PNG or BMP file.");

            apply_winui3_window_frame(hwnd, st->dark, false);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            UINT id = dis->CtlID;
            if (id == ID_AN_SAVE) {
                draw_fluent_button(dis, FluentBtnStyle::Accent, st->dark);
                return TRUE;
            }
            if (id >= ID_AN_PEN && id <= ID_AN_REDACT) {
                bool active = (static_cast<int>(id - ID_AN_PEN) == static_cast<int>(st->active_tool));
                draw_fluent_button(dis, active ? FluentBtnStyle::Accent : FluentBtnStyle::Standard, st->dark);
                return TRUE;
            }
            draw_fluent_button(dis, FluentBtnStyle::Standard, st->dark);
            return TRUE;
        }

        case WM_LBUTTONDOWN: {
            int y = static_cast<short>(HIWORD(lp));
            if (y < kToolbarH) return 0;
            int x = static_cast<short>(LOWORD(lp));
            POINT p = {x, y - kToolbarH};
            st->drawing = true;
            st->current_op = DrawOp{};
            st->current_op.tool = st->active_tool;
            if (st->active_tool == ToolKind::Highlight) {
                st->current_op.color = RGB(255, 248, 90);
                st->current_op.width = 16;
            } else if (st->active_tool == ToolKind::Redact) {
                st->current_op.color = RGB(0, 0, 0);
                st->current_op.width = 1;
            } else {
                st->current_op.color = RGB(225, 28, 28);
                st->current_op.width = 3;
            }
            st->current_op.pts.push_back(p);
            if (st->active_tool != ToolKind::Pen && st->active_tool != ToolKind::Highlight) {
                st->current_op.pts.push_back(p);
            }
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!st->drawing) return 0;
            POINT p = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp)) - kToolbarH};
            if (st->active_tool == ToolKind::Pen || st->active_tool == ToolKind::Highlight) {
                st->current_op.pts.push_back(p);
            } else if (st->current_op.pts.size() >= 2) {
                st->current_op.pts[1] = p;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        case WM_LBUTTONUP: {
            if (st->drawing) {
                st->drawing = false;
                ReleaseCapture();
                st->ops.push_back(st->current_op);
                HBITMAP flat = render_annotated_bitmap(st);
                copy_bitmap_to_clipboard(hwnd, flat);
                DeleteObject(flat);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                DestroyWindow(hwnd);
            } else if ((wp == 'Z' || wp == 'z') && (GetKeyState(VK_CONTROL) & 0x8000)) {
                if (!st->ops.empty()) {
                    st->ops.pop_back();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_AN_PEN:    st->active_tool = ToolKind::Pen;       update_tool_buttons(st, hwnd); break;
                case ID_AN_HI:     st->active_tool = ToolKind::Highlight; update_tool_buttons(st, hwnd); break;
                case ID_AN_ARROW:  st->active_tool = ToolKind::Arrow;     update_tool_buttons(st, hwnd); break;
                case ID_AN_RECT:   st->active_tool = ToolKind::Rect;      update_tool_buttons(st, hwnd); break;
                case ID_AN_REDACT: st->active_tool = ToolKind::Redact;    update_tool_buttons(st, hwnd); break;
                case ID_AN_UNDO:
                    if (!st->ops.empty()) {
                        st->ops.pop_back();
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                    break;
                case ID_AN_COPY: {
                    HBITMAP flat = render_annotated_bitmap(st);
                    copy_bitmap_to_clipboard(hwnd, flat);
                    DeleteObject(flat);
                    st->status_label = L"Copied!";
                    RECT bar = {580, 0, 900, kToolbarH};
                    InvalidateRect(hwnd, &bar, FALSE);
                    break;
                }
                case ID_AN_SAVE: {
                    wchar_t file[MAX_PATH] = L"screenshot.png";
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"PNG Image (*.png)\0*.png\0Bitmap (*.bmp)\0*.bmp\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.lpstrDefExt = L"png";
                    ofn.Flags = OFN_OVERWRITEPROMPT;
                    if (GetSaveFileNameW(&ofn)) {
                        HBITMAP flat = render_annotated_bitmap(st);
                        std::wstring path(file);
                        bool ok = (ofn.nFilterIndex == 2) ? save_hbitmap_bmp_gdi(flat, path)
                                                          : save_hbitmap_png_wic(flat, path);
                        DeleteObject(flat);
                        st->status_label = ok ? L"Saved!" : L"Save failed";
                        RECT bar = {580, 0, 900, kToolbarH};
                        InvalidateRect(hwnd, &bar, FALSE);
                    }
                    break;
                }
            }
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT cr = {};
            GetClientRect(hwnd, &cr);
            FluentPalette pal = get_fluent_palette(st ? st->dark : false);

            // Modern WinUI 3 Fluent Mica toolbar
            RECT bar = {0, 0, cr.right, kToolbarH};
            HBRUSH tbr = CreateSolidBrush(pal.bg);
            FillRect(dc, &bar, tbr);
            DeleteObject(tbr);

            RECT line = {0, kToolbarH - 1, cr.right, kToolbarH};
            HBRUSH lbr = CreateSolidBrush(pal.border_strong);
            FillRect(dc, &line, lbr);
            DeleteObject(lbr);

            // Vertical subtle divider between drawing tools & file actions
            HPEN dp = CreatePen(PS_SOLID, 1, pal.border);
            HGDIOBJ odp = SelectObject(dc, dp);
            MoveToEx(dc, 345, 11, nullptr);
            LineTo(dc, 345, kToolbarH - 11);
            SelectObject(dc, odp);
            DeleteObject(dp);

            // Active tool status pill on right
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, pal.text_muted);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_SEMIBOLD));
            RECT lr = {584, 0, cr.right - 12, kToolbarH};
            DrawTextW(dc, st->status_label.c_str(), -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);

            HDC src_dc = CreateCompatibleDC(dc);
            HGDIOBJ old = SelectObject(src_dc, st->base_bmp);
            BitBlt(dc, 0, kToolbarH, st->img_w, st->img_h, src_dc, 0, 0, SRCCOPY);
            SelectObject(src_dc, old);
            DeleteDC(src_dc);

            for (const auto& op : st->ops) {
                draw_op_on_dc(dc, op, 0, kToolbarH);
            }
            if (st->drawing) {
                draw_op_on_dc(dc, st->current_op, 0, kToolbarH);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void launch_annotation_editor(HINSTANCE hInst, HBITMAP crop_bmp, int w, int h) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = annot_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    wc.hbrBackground = get_canvas_brush();
    wc.lpszClassName = L"W32B_ScreenClipAnnot";
    RegisterClassExW(&wc);

    AnnotState st;
    st.hInst = hInst;
    st.base_bmp = crop_bmp;
    st.img_w = w;
    st.img_h = h;

    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int win_w = std::min<int>(wa.right - wa.left - 40, std::max<int>(720, w + 24));
    int win_h = std::min<int>(wa.bottom - wa.top - 40, std::max<int>(280, h + kToolbarH + 46));

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge ScreenClip — Annotate & Save",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, win_w, win_h, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    center_window(hwnd);
    run_window_loop(hwnd);
}

// ============================================================================
// Fullscreen Region Capture Overlay (WinUI 3 Floating Pill Bar + Corner Handles)
// ============================================================================

struct ClipState {
    HINSTANCE hInst = nullptr;
    int vx = 0, vy = 0, vw = 0, vh = 0;
    HDC mem_dc = nullptr;
    HBITMAP full_bmp = nullptr;
    HBITMAP old_bmp = nullptr;
    HDC dim_dc = nullptr;
    HBITMAP dim_bmp = nullptr;
    HBITMAP old_dim = nullptr;

    bool dragging = false;
    POINT pt_start = {};
    POINT pt_curr = {};

    HBITMAP captured_for_editor = nullptr;
    int cap_w = 0;
    int cap_h = 0;

    ~ClipState() {
        if (mem_dc) {
            if (old_bmp) SelectObject(mem_dc, old_bmp);
            DeleteDC(mem_dc);
        }
        if (full_bmp) DeleteObject(full_bmp);
        if (dim_dc) {
            if (old_dim) SelectObject(dim_dc, old_dim);
            DeleteDC(dim_dc);
        }
        if (dim_bmp) DeleteObject(dim_bmp);
        if (captured_for_editor) DeleteObject(captured_for_editor);
    }
};

void finish_capture(ClipState* st, HWND hwnd, RECT r, bool prompt_save, bool open_editor) {
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w <= 2 || h <= 2) return;

    HDC screen_dc = GetDC(nullptr);
    HDC crop_dc = CreateCompatibleDC(screen_dc);
    HBITMAP crop_bmp = CreateCompatibleBitmap(screen_dc, w, h);
    HBITMAP prev = static_cast<HBITMAP>(SelectObject(crop_dc, crop_bmp));
    BitBlt(crop_dc, 0, 0, w, h, st->mem_dc, r.left, r.top, SRCCOPY);
    SelectObject(crop_dc, prev);

    copy_bitmap_to_clipboard(hwnd, crop_bmp);

    if (prompt_save) {
        ShowWindow(hwnd, SW_HIDE);
        wchar_t file[MAX_PATH] = L"screenshot.png";
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = L"PNG Image (*.png)\0*.png\0Bitmap (*.bmp)\0*.bmp\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"png";
        ofn.Flags = OFN_OVERWRITEPROMPT;
        if (GetSaveFileNameW(&ofn)) {
            if (ofn.nFilterIndex == 2) save_hbitmap_bmp_gdi(crop_bmp, file);
            else save_hbitmap_png_wic(crop_bmp, file);
        }
        DeleteObject(crop_bmp);
    } else if (open_editor) {
        st->captured_for_editor = crop_bmp;
        st->cap_w = w;
        st->cap_h = h;
    } else {
        DeleteObject(crop_bmp);
    }

    DeleteDC(crop_dc);
    ReleaseDC(nullptr, screen_dc);
}

void capture_desktop(ClipState* st) {
    st->vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    st->vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    st->vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    st->vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (st->vw <= 0 || st->vh <= 0) {
        st->vx = 0; st->vy = 0;
        st->vw = GetSystemMetrics(SM_CXSCREEN);
        st->vh = GetSystemMetrics(SM_CYSCREEN);
    }

    HDC screen = GetDC(nullptr);
    st->mem_dc = CreateCompatibleDC(screen);
    st->full_bmp = CreateCompatibleBitmap(screen, st->vw, st->vh);
    st->old_bmp = static_cast<HBITMAP>(SelectObject(st->mem_dc, st->full_bmp));
    BitBlt(st->mem_dc, 0, 0, st->vw, st->vh, screen, st->vx, st->vy, SRCCOPY | CAPTUREBLT);

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = st->vw;
    bmi.bmiHeader.biHeight = -st->vh;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    BYTE* pixels = nullptr;
    st->dim_dc = CreateCompatibleDC(screen);
    st->dim_bmp = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
    st->old_dim = static_cast<HBITMAP>(SelectObject(st->dim_dc, st->dim_bmp));
    BitBlt(st->dim_dc, 0, 0, st->vw, st->vh, st->mem_dc, 0, 0, SRCCOPY);
    if (pixels) {
        size_t total = static_cast<size_t>(st->vw) * static_cast<size_t>(st->vh) * 4;
        for (size_t i = 0; i < total; i += 4) {
            pixels[i + 0] = static_cast<BYTE>(pixels[i + 0] / 2);
            pixels[i + 1] = static_cast<BYTE>(pixels[i + 1] / 2);
            pixels[i + 2] = static_cast<BYTE>(pixels[i + 2] / 2);
        }
    }
    ReleaseDC(nullptr, screen);
}

RECT norm_rect(POINT a, POINT b) {
    RECT r;
    r.left = std::min(a.x, b.x);
    r.top = std::min(a.y, b.y);
    r.right = std::max(a.x, b.x);
    r.bottom = std::max(a.y, b.y);
    return r;
}

LRESULT CALLBACK clip_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ClipState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<ClipState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            return 0;
        }

        case WM_LBUTTONDOWN:
            st->dragging = true;
            st->pt_start.x = static_cast<short>(LOWORD(lp));
            st->pt_start.y = static_cast<short>(HIWORD(lp));
            st->pt_curr = st->pt_start;
            SetCapture(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_MOUSEMOVE:
            if (st->dragging) {
                st->pt_curr.x = static_cast<short>(LOWORD(lp));
                st->pt_curr.y = static_cast<short>(HIWORD(lp));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP:
            if (st->dragging) {
                st->dragging = false;
                ReleaseCapture();
                RECT r = norm_rect(st->pt_start, st->pt_curr);
                bool shift_save = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                bool ctrl_quick = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                finish_capture(st, hwnd, r, shift_save, !shift_save && !ctrl_quick);
                DestroyWindow(hwnd);
            }
            return 0;

        case WM_RBUTTONUP:
            DestroyWindow(hwnd);
            return 0;

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                DestroyWindow(hwnd);
            } else if (wp == 'F' || wp == 'f') {
                RECT full = {0, 0, st->vw, st->vh};
                bool shift_save = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                bool ctrl_quick = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                finish_capture(st, hwnd, full, shift_save, !shift_save && !ctrl_quick);
                DestroyWindow(hwnd);
            }
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            BitBlt(dc, 0, 0, st->vw, st->vh, st->dim_dc, 0, 0, SRCCOPY);

            if (st->dragging) {
                RECT r = norm_rect(st->pt_start, st->pt_curr);
                int rw = r.right - r.left;
                int rh = r.bottom - r.top;
                if (rw > 0 && rh > 0) {
                    BitBlt(dc, r.left, r.top, rw, rh, st->mem_dc, r.left, r.top, SRCCOPY);
                    HPEN pen = CreatePen(PS_SOLID, 2, RGB(96, 205, 255));
                    HGDIOBJ old_p = SelectObject(dc, pen);
                    HGDIOBJ old_b = SelectObject(dc, GetStockObject(NULL_BRUSH));
                    Rectangle(dc, r.left, r.top, r.right, r.bottom);
                    SelectObject(dc, old_b);
                    SelectObject(dc, old_p);
                    DeleteObject(pen);

                    // Crisp WinUI 3 corner grab handles
                    HBRUSH hbr = CreateSolidBrush(RGB(255, 255, 255));
                    HPEN hpen = CreatePen(PS_SOLID, 1, RGB(0, 103, 192));
                    HGDIOBJ ob2 = SelectObject(dc, hbr);
                    HGDIOBJ op2 = SelectObject(dc, hpen);
                    POINT corners[4] = {{r.left, r.top}, {r.right, r.top}, {r.left, r.bottom}, {r.right, r.bottom}};
                    for (const auto& pt : corners) {
                        Ellipse(dc, pt.x - 4, pt.y - 4, pt.x + 5, pt.y + 5);
                    }
                    SelectObject(dc, ob2);
                    SelectObject(dc, op2);
                    DeleteObject(hbr);
                    DeleteObject(hpen);

                    // Live floating dimension pill badge
                    std::wstring dim_txt = std::to_wstring(rw) + L" \u00D7 " + std::to_wstring(rh) + L" px";
                    int py = (r.top > 34) ? (r.top - 28) : (r.bottom + 8);
                    RECT dpill = {r.left, py, r.left + 98, py + 22};
                    HBRUSH dbr = CreateSolidBrush(RGB(32, 32, 32));
                    HPEN dpen = CreatePen(PS_SOLID, 1, RGB(96, 205, 255));
                    HGDIOBJ ob3 = SelectObject(dc, dbr);
                    HGDIOBJ op3 = SelectObject(dc, dpen);
                    RoundRect(dc, dpill.left, dpill.top, dpill.right, dpill.bottom, 10, 10);
                    SelectObject(dc, ob3);
                    SelectObject(dc, op3);
                    DeleteObject(dbr);
                    DeleteObject(dpen);

                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, RGB(244, 244, 244));
                    HGDIOBJ of2 = SelectObject(dc, get_fluent_font(11, FW_SEMIBOLD));
                    DrawTextW(dc, dim_txt.c_str(), -1, &dpill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(dc, of2);
                }
            }

            // Centered Floating WinUI 3 Dark Pill Instruction Bar at top of screen
            int pill_w = std::min(680, st->vw - 32);
            int pill_x = (st->vw - pill_w) / 2;
            RECT pill = {pill_x, 14, pill_x + pill_w, 50};
            HBRUSH pbr = CreateSolidBrush(RGB(32, 32, 32));
            HPEN ppen = CreatePen(PS_SOLID, 1, RGB(82, 82, 82));
            HGDIOBJ ob = SelectObject(dc, pbr);
            HGDIOBJ op = SelectObject(dc, ppen);
            RoundRect(dc, pill.left, pill.top, pill.right, pill.bottom, 16, 16);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(pbr);
            DeleteObject(ppen);

            HBRUSH abr = CreateSolidBrush(RGB(96, 205, 255));
            HPEN ap = CreatePen(PS_SOLID, 1, RGB(96, 205, 255));
            HGDIOBJ ob4 = SelectObject(dc, abr);
            HGDIOBJ op4 = SelectObject(dc, ap);
            RoundRect(dc, pill.left + 10, pill.top + 9, pill.left + 14, pill.bottom - 9, 4, 4);
            SelectObject(dc, ob4);
            SelectObject(dc, op4);
            DeleteObject(abr);
            DeleteObject(ap);

            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(244, 244, 244));
            HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_SEMIBOLD));
            const wchar_t* banner = L"Drag to Snip & Annotate   \u2022   Ctrl = Quick Copy   \u2022   Shift = Save PNG   \u2022   F = Fullscreen   \u2022   Esc = Cancel";
            RECT br = {pill.left + 20, pill.top, pill.right - 12, pill.bottom};
            DrawTextW(dc, banner, -1, &br, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_screenclip(HINSTANCE hInst, const std::wstring&) {
    ClipState st;
    st.hInst = hInst;
    capture_desktop(&st);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = clip_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
    wc.lpszClassName = L"W32B_ScreenClip";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Win32Bridge ScreenClip",
        WS_POPUP,
        st.vx, st.vy, st.vw, st.vh, nullptr, nullptr, hInst, &st);
    int rc = run_window_loop(hwnd);

    if (st.captured_for_editor) {
        launch_annotation_editor(hInst, st.captured_for_editor, st.cap_w, st.cap_h);
    }
    return rc;
}

} // namespace w32b

#endif // _WIN32
