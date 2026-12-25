#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>

namespace w32b {

namespace {

enum ProjCtrl {
    ID_P_INTERNAL = 7201,
    ID_P_CLONE = 7202,
    ID_P_EXTEND = 7203,
    ID_P_EXTERNAL = 7204,
    ID_P_CLOSE = 7205,
};

bool apply_topology(UINT32 flags) {
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (!u32) return false;
    using SetDispCfgFn = LONG(WINAPI*)(UINT32, const void*, UINT32, const void*, UINT32);
    auto fn = reinterpret_cast<SetDispCfgFn>(GetProcAddress(u32, "SetDisplayConfig"));
    if (!fn) return false;
    // SDC_APPLY = 0x80
    return fn(0, nullptr, 0, nullptr, 0x00000080U | flags) == ERROR_SUCCESS;
}

LRESULT CALLBACK proj_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            HINSTANCE hInst = cs->hInstance;

            HWND title = CreateWindowExW(0, L"STATIC", L"Press 1-4 or click a display mode:",
                WS_CHILD | WS_VISIBLE, 14, 10, 230, 20, hwnd, nullptr, hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                258, 6, 26, 22, hwnd, reinterpret_cast<HMENU>(ID_P_CLOSE), hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"1.  PC screen only (Internal)",   WS_CHILD | WS_VISIBLE, 14, 38, 270, 38, hwnd, reinterpret_cast<HMENU>(ID_P_INTERNAL), hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"2.  Duplicate (Clone)",           WS_CHILD | WS_VISIBLE, 14, 82, 270, 38, hwnd, reinterpret_cast<HMENU>(ID_P_CLONE), hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"3.  Extend",                      WS_CHILD | WS_VISIBLE, 14, 126, 270, 38, hwnd, reinterpret_cast<HMENU>(ID_P_EXTEND), hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"4.  Second screen only (External)", WS_CHILD | WS_VISIBLE, 14, 170, 270, 38, hwnd, reinterpret_cast<HMENU>(ID_P_EXTERNAL), hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == '1') SendMessageW(hwnd, WM_COMMAND, ID_P_INTERNAL, 0);
            else if (wp == '2') SendMessageW(hwnd, WM_COMMAND, ID_P_CLONE, 0);
            else if (wp == '3') SendMessageW(hwnd, WM_COMMAND, ID_P_EXTEND, 0);
            else if (wp == '4') SendMessageW(hwnd, WM_COMMAND, ID_P_EXTERNAL, 0);
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(hwnd);
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_P_INTERNAL: apply_topology(0x00000001U); DestroyWindow(hwnd); break; // SDC_TOPOLOGY_INTERNAL
                case ID_P_CLONE:    apply_topology(0x00000002U); DestroyWindow(hwnd); break; // SDC_TOPOLOGY_CLONE
                case ID_P_EXTEND:   apply_topology(0x00000004U); DestroyWindow(hwnd); break; // SDC_TOPOLOGY_EXTEND
                case ID_P_EXTERNAL: apply_topology(0x00000008U); DestroyWindow(hwnd); break; // SDC_TOPOLOGY_EXTERNAL
                case ID_P_CLOSE:    DestroyWindow(hwnd); break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_projection(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = proj_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_ProjFlyout";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Project",
        WS_POPUP | WS_BORDER,
        0, 0, 298, 222, nullptr, nullptr, hInst, nullptr);
    install_pro_chrome(hwnd, hInst, L"Display Projection", L"", true);
    position_bottom_right_flyout(hwnd, 298, 222 + kCompactHeaderH);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
