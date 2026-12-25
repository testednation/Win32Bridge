#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commdlg.h>
#include <wincodec.h>
#include <algorithm>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum PhotoCtrl {
    ID_PH_OPEN = 8301,
    ID_PH_PREV = 8302,
    ID_PH_NEXT = 8303,
    ID_PH_ZIN = 8304,
    ID_PH_ZOUT = 8305,
    ID_PH_FIT = 8306,
    ID_PH_ROT = 8307,
};

struct PhotoState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HBITMAP bmp = nullptr;
    UINT img_w = 0;
    UINT img_h = 0;
    double zoom = 0.0; // 0.0 = fit to window
    int rot_steps = 0; // 0..3 (90 deg steps)
    std::wstring current_path;
    std::vector<std::wstring> folder_files;
    int folder_idx = -1;

    ~PhotoState() {
        if (bmp) DeleteObject(bmp);
    }
};

bool is_image_ext(const std::wstring& name) {
    size_t dot = name.find_last_of(L'.');
    if (dot == std::wstring::npos) return false;
    std::wstring ext = name.substr(dot);
    for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
    return ext == L".png" || ext == L".jpg" || ext == L".jpeg" ||
           ext == L".bmp" || ext == L".gif" || ext == L".tif" ||
           ext == L".tiff" || ext == L".webp" || ext == L".ico";
}

bool load_image_wic(PhotoState* st, const std::wstring& path) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, reinterpret_cast<void**>(&factory))) || !factory) {
        return false;
    }

    bool ok = false;
    IWICBitmapDecoder* dec = nullptr;
    if (SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                     WICDecodeMetadataCacheOnLoad, &dec)) && dec) {
        IWICBitmapFrameDecode* frame = nullptr;
        if (SUCCEEDED(dec->GetFrame(0, &frame)) && frame) {
            IWICBitmapSource* src = frame;
            IWICBitmapFlipRotator* rotator = nullptr;
            if ((st->rot_steps % 4) != 0 && SUCCEEDED(factory->CreateBitmapFlipRotator(&rotator)) && rotator) {
                WICBitmapTransformOptions opt = WICBitmapTransformRotate0;
                int r = st->rot_steps % 4;
                if (r == 1) opt = WICBitmapTransformRotate90;
                else if (r == 2) opt = WICBitmapTransformRotate180;
                else if (r == 3) opt = WICBitmapTransformRotate270;
                if (SUCCEEDED(rotator->Initialize(frame, opt))) {
                    src = rotator;
                }
            }

            IWICFormatConverter* conv = nullptr;
            if (SUCCEEDED(factory->CreateFormatConverter(&conv)) && conv) {
                if (SUCCEEDED(conv->Initialize(src, GUID_WICPixelFormat32bppBGRA,
                                               WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
                    UINT w = 0, h = 0;
                    conv->GetSize(&w, &h);
                    if (w > 0 && h > 0) {
                        BITMAPINFO bmi = {};
                        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                        bmi.bmiHeader.biWidth = static_cast<LONG>(w);
                        bmi.bmiHeader.biHeight = -static_cast<LONG>(h);
                        bmi.bmiHeader.biPlanes = 1;
                        bmi.bmiHeader.biBitCount = 32;
                        bmi.bmiHeader.biCompression = BI_RGB;

                        void* bits = nullptr;
                        HDC screen = GetDC(nullptr);
                        HBITMAP dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
                        ReleaseDC(nullptr, screen);

                        if (dib && bits) {
                            UINT stride = w * 4;
                            if (SUCCEEDED(conv->CopyPixels(nullptr, stride, stride * h, static_cast<BYTE*>(bits)))) {
                                if (st->bmp) DeleteObject(st->bmp);
                                st->bmp = dib;
                                st->img_w = w;
                                st->img_h = h;
                                st->current_path = path;
                                ok = true;
                            } else {
                                DeleteObject(dib);
                            }
                        }
                    }
                }
                conv->Release();
            }
            if (rotator) rotator->Release();
            frame->Release();
        }
        dec->Release();
    }
    factory->Release();
    return ok;
}

void index_sibling_images(PhotoState* st, const std::wstring& path) {
    st->folder_files.clear();
    st->folder_idx = -1;
    size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    std::wstring dir = path.substr(0, slash + 1);
    WIN32_FIND_DATAW fd = {};
    HANDLE hf = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (hf == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && is_image_ext(fd.cFileName)) {
            st->folder_files.push_back(dir + fd.cFileName);
        }
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);
    std::sort(st->folder_files.begin(), st->folder_files.end());
    for (size_t i = 0; i < st->folder_files.size(); ++i) {
        if (_wcsicmp(st->folder_files[i].c_str(), path.c_str()) == 0) {
            st->folder_idx = static_cast<int>(i);
            break;
        }
    }
}

void update_photo_title(PhotoState* st) {
    if (st->current_path.empty()) {
        SetWindowTextW(st->hwnd, L"Win32Bridge — Native WIC Photo Viewer");
        return;
    }
    size_t sl = st->current_path.find_last_of(L"\\/");
    std::wstring fname = (sl != std::wstring::npos) ? st->current_path.substr(sl + 1) : st->current_path;
    std::wstring z = (st->zoom <= 0.0) ? L"Fit" : (std::to_wstring(static_cast<int>(st->zoom * 100.0)) + L"%");
    std::wstring title = fname + L" (" + std::to_wstring(st->img_w) + L"x" + std::to_wstring(st->img_h) +
                         L", " + z + L") — Win32Bridge Photos";
    SetWindowTextW(st->hwnd, title.c_str());
}

void open_photo_file(PhotoState* st, const std::wstring& path) {
    st->rot_steps = 0;
    st->zoom = 0.0;
    if (load_image_wic(st, path)) {
        index_sibling_images(st, path);
        update_photo_title(st);
        InvalidateRect(st->hwnd, nullptr, TRUE);
    }
}

void prompt_open(PhotoState* st) {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = st->hwnd;
    ofn.lpstrFilter = L"Images (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.webp)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        open_photo_file(st, file);
    }
}

LRESULT CALLBACK photo_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PhotoState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<PhotoState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"BUTTON", L"Open...",   WS_CHILD | WS_VISIBLE, 8, 6, 70, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_OPEN), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"< Prev",    WS_CHILD | WS_VISIBLE, 84, 6, 65, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_PREV), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Next >",    WS_CHILD | WS_VISIBLE, 155, 6, 65, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_NEXT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Zoom +",    WS_CHILD | WS_VISIBLE, 232, 6, 65, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_ZIN), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Zoom -",    WS_CHILD | WS_VISIBLE, 303, 6, 65, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_ZOUT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Fit",       WS_CHILD | WS_VISIBLE, 374, 6, 55, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_FIT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Rotate 90", WS_CHILD | WS_VISIBLE, 435, 6, 80, 26, hwnd, reinterpret_cast<HMENU>(ID_PH_ROT), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            if (!st->current_path.empty()) {
                open_photo_file(st, st->current_path);
            }
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_PH_OPEN: prompt_open(st); break;
                case ID_PH_PREV:
                    if (!st->folder_files.empty() && st->folder_idx >= 0) {
                        int n = static_cast<int>(st->folder_files.size());
                        int idx = (st->folder_idx - 1 + n) % n;
                        open_photo_file(st, st->folder_files[static_cast<size_t>(idx)]);
                    }
                    break;
                case ID_PH_NEXT:
                    if (!st->folder_files.empty() && st->folder_idx >= 0) {
                        int n = static_cast<int>(st->folder_files.size());
                        int idx = (st->folder_idx + 1) % n;
                        open_photo_file(st, st->folder_files[static_cast<size_t>(idx)]);
                    }
                    break;
                case ID_PH_ZIN:
                    st->zoom = (st->zoom <= 0.0) ? 1.25 : std::min(8.0, st->zoom * 1.25);
                    update_photo_title(st);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    break;
                case ID_PH_ZOUT:
                    st->zoom = (st->zoom <= 0.0) ? 0.75 : std::max(0.1, st->zoom / 1.25);
                    update_photo_title(st);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    break;
                case ID_PH_FIT:
                    st->zoom = 0.0;
                    update_photo_title(st);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    break;
                case ID_PH_ROT:
                    if (!st->current_path.empty()) {
                        st->rot_steps = (st->rot_steps + 1) % 4;
                        load_image_wic(st, st->current_path);
                        update_photo_title(st);
                        InvalidateRect(hwnd, nullptr, TRUE);
                    }
                    break;
            }
            return 0;

        case WM_KEYDOWN:
            if (wp == VK_LEFT) SendMessageW(hwnd, WM_COMMAND, ID_PH_PREV, 0);
            else if (wp == VK_RIGHT) SendMessageW(hwnd, WM_COMMAND, ID_PH_NEXT, 0);
            else if (wp == VK_OEM_PLUS || wp == VK_ADD) SendMessageW(hwnd, WM_COMMAND, ID_PH_ZIN, 0);
            else if (wp == VK_OEM_MINUS || wp == VK_SUBTRACT) SendMessageW(hwnd, WM_COMMAND, ID_PH_ZOUT, 0);
            else if (wp == '0') SendMessageW(hwnd, WM_COMMAND, ID_PH_FIT, 0);
            else if (wp == 'R' || wp == 'r') SendMessageW(hwnd, WM_COMMAND, ID_PH_ROT, 0);
            return 0;

        case WM_MOUSEWHEEL: {
            short delta = GET_WHEEL_DELTA_WPARAM(wp);
            SendMessageW(hwnd, WM_COMMAND, delta > 0 ? ID_PH_ZIN : ID_PH_ZOUT, 0);
            return 0;
        }

        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT cr = {};
            GetClientRect(hwnd, &cr);
            const int top_bar = 40;

            // Deep-navy toolbar + 2px gold accent strip
            RECT bar = {0, 0, cr.right, top_bar};
            HBRUSH navy = CreateSolidBrush(kColNavy);
            FillRect(dc, &bar, navy);
            DeleteObject(navy);
            RECT gold = {0, top_bar - 2, cr.right, top_bar};
            HBRUSH gbr = CreateSolidBrush(kColGold);
            FillRect(dc, &gold, gbr);
            DeleteObject(gbr);

            if (cr.right > 620) {
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(188, 206, 232));
                SelectObject(dc, get_header_sub_font());
                RECT brand = {528, 0, cr.right - 12, top_bar - 2};
                DrawTextW(dc, L"Win32Bridge Photo Viewer", -1, &brand,
                          DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }

            // Dark slate canvas below toolbar
            RECT canvas = {0, top_bar, cr.right, cr.bottom};
            HBRUSH bg = CreateSolidBrush(RGB(20, 24, 32));
            FillRect(dc, &canvas, bg);
            DeleteObject(bg);

            if (st->bmp && st->img_w > 0 && st->img_h > 0) {
                int cw = std::max(1, static_cast<int>(canvas.right - canvas.left));
                int ch = std::max(1, static_cast<int>(canvas.bottom - canvas.top));
                double scale = st->zoom;
                if (scale <= 0.0) {
                    scale = std::min(static_cast<double>(cw) / st->img_w, static_cast<double>(ch) / st->img_h);
                    if (scale > 1.0) scale = 1.0;
                }
                int dw = std::max(1, static_cast<int>(st->img_w * scale));
                int dh = std::max(1, static_cast<int>(st->img_h * scale));
                int dx = (cw - dw) / 2;
                int dy = top_bar + (ch - dh) / 2;

                HDC mem = CreateCompatibleDC(dc);
                HGDIOBJ old = SelectObject(mem, st->bmp);
                SetStretchBltMode(dc, HALFTONE);
                StretchBlt(dc, dx, dy, dw, dh, mem, 0, 0, static_cast<int>(st->img_w), static_cast<int>(st->img_h), SRCCOPY);
                SelectObject(mem, old);
                DeleteDC(mem);
            } else {
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, RGB(192, 204, 222));
                SelectObject(dc, get_ui_font());
                DrawTextW(dc, L"Click 'Open...' to view an image (PNG, JPG, BMP, GIF, TIFF, WebP).\nKeys: Left/Right = Next/Prev  |  +/- = Zoom  |  0 = Fit  |  R = Rotate",
                          -1, &canvas, DT_CENTER | DT_VCENTER);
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

} // namespace

int run_app_photos(HINSTANCE hInst, const std::wstring& uri_str) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = photo_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = get_canvas_brush();
    wc.lpszClassName = L"W32B_PhotoApp";
    RegisterClassExW(&wc);

    PhotoState st;
    st.hInst = hInst;
    ParsedUri u = parse_uri(wide_to_utf8(uri_str));
    if (u.valid) {
        std::string f = u.param("file");
        if (!f.empty()) st.current_path = utf8_to_wide(f);
    } else if (!uri_str.empty() && GetFileAttributesW(uri_str.c_str()) != INVALID_FILE_ATTRIBUTES) {
        st.current_path = uri_str;
    }

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Native WIC Photo Viewer",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 900, 640,
        nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
