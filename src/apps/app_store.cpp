#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <string>

namespace w32b {

namespace {

enum StoreCtrl {
    ID_ST_QUERY = 8201,
    ID_ST_SEARCH = 8202,
    ID_ST_INSTALL = 8203,
    ID_ST_LIST = 8204,
    ID_ST_UPGRADE = 8205,
    ID_ST_OUT = 8206,
    ID_ST_STATUS = 8207,
};

constexpr UINT WM_STORE_DONE = WM_APP + 61;

struct StoreState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND edit_query = nullptr;
    HWND edit_out = nullptr;
    HWND lbl_status = nullptr;
    bool busy = false;
    std::wstring pending_cmd;
    std::wstring output;
    std::wstring initial_query;
};

DWORD WINAPI store_worker(LPVOID param) {
    auto* st = reinterpret_cast<StoreState*>(param);
    std::string out;
    bool ok = run_hidden_command_capture(st->pending_cmd, out, 180000);
    // Normalize LF -> CRLF for Win32 EDIT control
    std::string crlf;
    crlf.reserve(out.size() + 256);
    for (size_t i = 0; i < out.size(); ++i) {
        if (out[i] == '\n' && (i == 0 || out[i - 1] != '\r')) crlf.push_back('\r');
        crlf.push_back(out[i]);
    }
    st->output = ok ? utf8_to_wide(crlf)
                    : L"winget.exe was not found on PATH.\r\nInstall App Installer / winget or place winget.exe in PATH.";
    PostMessageW(st->hwnd, WM_STORE_DONE, 0, 0);
    return 0;
}

void run_winget(StoreState* st, const std::wstring& cmd, const wchar_t* status) {
    if (st->busy) return;
    st->busy = true;
    st->pending_cmd = cmd;
    SetWindowTextW(st->lbl_status, status);
    SetWindowTextW(st->edit_out, L"Running command...");
    HANDLE th = CreateThread(nullptr, 0, store_worker, st, 0, nullptr);
    if (th) CloseHandle(th);
}

LRESULT CALLBACK store_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<StoreState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<StoreState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC", L"Package Name / ID (winget):",
                WS_CHILD | WS_VISIBLE, 14, 14, 175, 22, hwnd, nullptr, st->hInst, nullptr);
            st->edit_query = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->initial_query.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 194, 11, 290, 24,
                hwnd, reinterpret_cast<HMENU>(ID_ST_QUERY), st->hInst, nullptr);

            HWND b_sr = CreateWindowExW(0, L"BUTTON", L"Search",          WS_CHILD | WS_VISIBLE, 494, 10, 88, 26, hwnd, reinterpret_cast<HMENU>(ID_ST_SEARCH), st->hInst, nullptr);
            HWND b_in = CreateWindowExW(0, L"BUTTON", L"Install ID",      WS_CHILD | WS_VISIBLE, 590, 10, 95, 26, hwnd, reinterpret_cast<HMENU>(ID_ST_INSTALL), st->hInst, nullptr);

            HWND b_ls = CreateWindowExW(0, L"BUTTON", L"List Installed",  WS_CHILD | WS_VISIBLE, 14, 44, 125, 26, hwnd, reinterpret_cast<HMENU>(ID_ST_LIST), st->hInst, nullptr);
            HWND b_up = CreateWindowExW(0, L"BUTTON", L"Upgrade All Packages", WS_CHILD | WS_VISIBLE, 149, 44, 165, 26, hwnd, reinterpret_cast<HMENU>(ID_ST_UPGRADE), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->edit_query, L"Type an app name (like Firefox, 7zip, VLC) or exact winget ID (like 7zip.7zip).");
            add_tooltip(tip, hwnd, b_sr, L"Search the winget software repository without needing the Microsoft Store.");
            add_tooltip(tip, hwnd, b_in, L"Download and silently install the package name or ID typed on the left.");
            add_tooltip(tip, hwnd, b_ls, L"List all applications currently installed on this PC via winget.");
            add_tooltip(tip, hwnd, b_up, L"Update every installed winget-managed application to its latest version.");

            st->edit_out = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                L"Zero-UWP Win32 Package Store (powered by winget).\r\n"
                L"Type a package name (e.g. 7zip, Notepad++, Firefox) and click Search or Install ID.",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL,
                14, 78, 672, 340, hwnd, reinterpret_cast<HMENU>(ID_ST_OUT), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 426, 672, 20, hwnd, reinterpret_cast<HMENU>(ID_ST_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->edit_out, WM_SETFONT, reinterpret_cast<WPARAM>(get_mono_font()), TRUE);
            return 0;
        }

        case WM_STORE_DONE:
            st->busy = false;
            SetWindowTextW(st->edit_out, st->output.c_str());
            SetWindowTextW(st->lbl_status, L"Done.");
            return 0;

        case WM_COMMAND: {
            wchar_t q[256] = {};
            GetWindowTextW(st->edit_query, q, 255);
            std::wstring qs(q);
            switch (LOWORD(wp)) {
                case ID_ST_SEARCH:
                    if (!qs.empty()) {
                        run_winget(st, L"winget search \"" + qs + L"\" --accept-source-agreements", L"Searching winget catalog...");
                    }
                    break;
                case ID_ST_INSTALL:
                    if (!qs.empty()) {
                        run_winget(st, L"winget install \"" + qs + L"\" --accept-source-agreements --accept-package-agreements", L"Installing package...");
                    }
                    break;
                case ID_ST_LIST:
                    run_winget(st, L"winget list", L"Listing installed packages...");
                    break;
                case ID_ST_UPGRADE:
                    run_winget(st, L"winget upgrade --all --accept-source-agreements --accept-package-agreements", L"Upgrading packages...");
                    break;
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_app_store(HINSTANCE hInst, const std::wstring& uri_str) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = store_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_StoreApp";
    RegisterClassExW(&wc);

    StoreState st;
    st.hInst = hInst;
    ParsedUri u = parse_uri(wide_to_utf8(uri_str));
    if (u.valid) {
        std::string q = u.param("query");
        if (q.empty()) q = u.param("productid");
        st.initial_query = utf8_to_wide(q);
    }

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Win32 Package Store (winget)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 714, 492, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Win32 Package Store (winget)",
        L"Search, install, list & upgrade desktop software without Microsoft Store",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
