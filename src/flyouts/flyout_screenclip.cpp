#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <algorithm>
#include <vector>

namespace w32b {

namespace {

struct ClipState {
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
    }
};

bool save_hbitmap_png_wic(HBITMAP hbmp, const std::wstring& path) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, reinterpret_cast<void**>(&factory))) || !factory) {
        return false;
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

void copy_rect_to_clipboard_and_optional_save(ClipState* st, HWND hwnd, RECT r, bool prompt_save) {
    int w = r.right - r.left;
    int h = r.bottom - r.top;
    if (w <= 2 || h <= 2) return;

    HDC screen_dc = GetDC(nullptr);
    HDC crop_dc = CreateCompatibleDC(screen_dc);
    HBITMAP crop_bmp = CreateCompatibleBitmap(screen_dc, w, h);
    HBITMAP prev = static_cast<HBITMAP>(SelectObject(crop_dc, crop_bmp));
    BitBlt(crop_dc, 0, 0, w, h, st->mem_dc, r.left, r.top, SRCCOPY);
    SelectObject(crop_dc, prev);

    // Put bitmap on clipboard (CF_BITMAP)
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        // Duplicate for clipboard ownership
        HBITMAP clip_copy = static_cast<HBITMAP>(CopyImage(crop_bmp, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION));
        if (clip_copy) {
            SetClipboardData(CF_BITMAP, clip_copy);
        }
        CloseClipboard();
    }

    if (prompt_save) {
        ShowWindow(hwnd, SW_HIDE);
        wchar_t file[MAX_PATH] = L"screenshot.png";
        OPENFILENAMEW ofn = {};
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = L"PNG Image (*.png)\0*.png\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = L"png";
        ofn.Flags = OFN_OVERWRITEPROMPT;
        if (GetSaveFileNameW(&ofn)) {
            save_hbitmap_png_wic(crop_bmp, file);
        }
    }

    DeleteObject(crop_bmp);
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

    // Pre-compute dimmed version (50% darkened DIB)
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
                copy_rect_to_clipboard_and_optional_save(st, hwnd, r, shift_save);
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
                copy_rect_to_clipboard_and_optional_save(st, hwnd, full, shift_save);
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
                    HPEN pen = CreatePen(PS_SOLID, 2, RGB(0, 174, 255));
                    HGDIOBJ old_p = SelectObject(dc, pen);
                    HGDIOBJ old_b = SelectObject(dc, GetStockObject(NULL_BRUSH));
                    Rectangle(dc, r.left, r.top, r.right, r.bottom);
                    SelectObject(dc, old_b);
                    SelectObject(dc, old_p);
                    DeleteObject(pen);
                }
            }

            // Instruction banner at top-center
            SetBkColor(dc, RGB(24, 24, 24));
            SetTextColor(dc, RGB(255, 255, 255));
            SelectObject(dc, get_ui_font());
            const wchar_t* banner = L"  Drag to copy region to Clipboard  |  Hold Shift to Save PNG  |  Press F for Fullscreen  |  Esc to Cancel  ";
            RECT br = {0, 12, st->vw, 38};
            DrawTextW(dc, banner, -1, &br, DT_CENTER | DT_SINGLELINE | DT_VCENTER);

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
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
