#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Minimal IVirtualDesktopManager COM definition (Win10/11; safely skipped on XP/7/8)
struct W32B_IVirtualDesktopManager : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsWindowOnCurrentVirtualDesktop(HWND topLevelWindow, BOOL* onCurrentDesktop) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetWindowDesktopId(HWND topLevelWindow, GUID* desktopId) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveWindowToDesktop(HWND topLevelWindow, REFGUID desktopId) = 0;
};

static const CLSID kClsidVirtualDesktopManager = {
    0xaa509086, 0x5ca9, 0x4c25, {0x8f, 0x95, 0x58, 0x9d, 0x3c, 0x07, 0xb4, 0x8a}
};
static const IID kIidVirtualDesktopManager = {
    0xa5cd92ff, 0x29be, 0x454c, {0x8d, 0x04, 0xd8, 0x28, 0x79, 0xfb, 0x3f, 0x1b}
};

enum DeskCtrl {
    ID_DK_FILTER = 7501,
    ID_DK_LIST = 7502,
    ID_DK_SWITCH = 7503,
    ID_DK_MINIMIZE = 7504,
    ID_DK_CLOSEWIN = 7505,
    ID_DK_REFRESH = 7506,
    ID_DK_PREV = 7507,
    ID_DK_NEXT = 7508,
    ID_DK_NEW = 7509,
    ID_DK_STATUS = 7510,
};

struct WinEntry {
    HWND hwnd = nullptr;
    std::wstring title;
    std::wstring exe_name;
    std::wstring desktop_state;
};

struct DeskState {
    HINSTANCE hInst = nullptr;
    HWND self_hwnd = nullptr;
    HWND edit_filter = nullptr;
    HWND lv = nullptr;
    HWND lbl_status = nullptr;
    W32B_IVirtualDesktopManager* vdm = nullptr;
    std::vector<WinEntry> all_wins;
    std::vector<size_t> filtered;

    ~DeskState() {
        if (vdm) vdm->Release();
    }
};

std::wstring get_exe_for_hwnd(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == 0) return L"";
    using QueryFullNameFn = BOOL(WINAPI*)(HANDLE, DWORD, LPWSTR, PDWORD);
    static QueryFullNameFn pQueryFull = reinterpret_cast<QueryFullNameFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryFullProcessImageNameW"));
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) hp = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) return L"PID " + std::to_wstring(pid);
    wchar_t path[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring out = L"PID " + std::to_wstring(pid);
    if (pQueryFull && pQueryFull(hp, 0, path, &sz)) {
        std::wstring full(path, sz);
        size_t pos = full.find_last_of(L"\\/");
        out = (pos != std::wstring::npos) ? full.substr(pos + 1) : full;
    }
    CloseHandle(hp);
    return out;
}

BOOL CALLBACK enum_top_windows(HWND h, LPARAM lp) {
    auto* st = reinterpret_cast<DeskState*>(lp);
    if (h == st->self_hwnd) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) != 0) return TRUE;

    int len = GetWindowTextLengthW(h);
    if (len <= 0) return TRUE;
    std::wstring title(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(h, &title[0], len + 1);
    while (!title.empty() && title.back() == L'\0') title.pop_back();
    if (title.empty() || title == L"Program Manager") return TRUE;

    WinEntry we;
    we.hwnd = h;
    we.title = title;
    we.exe_name = get_exe_for_hwnd(h);
    we.desktop_state = IsIconic(h) ? L"Minimized" : L"Current Desktop";

    if (st->vdm) {
        BOOL on_cur = TRUE;
        if (SUCCEEDED(st->vdm->IsWindowOnCurrentVirtualDesktop(h, &on_cur))) {
            if (!on_cur) we.desktop_state = L"Other Desktop";
            else if (IsIconic(h)) we.desktop_state = L"Current (Min)";
        }
    }

    st->all_wins.push_back(std::move(we));
    return TRUE;
}

void rebuild_filtered_list(DeskState* st) {
    ListView_DeleteAllItems(st->lv);
    st->filtered.clear();

    wchar_t qbuf[128] = {};
    if (st->edit_filter) GetWindowTextW(st->edit_filter, qbuf, 127);
    std::string needle = to_lower_ascii(wide_to_utf8(qbuf));

    for (size_t i = 0; i < st->all_wins.size(); ++i) {
        const auto& w = st->all_wins[i];
        if (!needle.empty()) {
            std::string hay = to_lower_ascii(wide_to_utf8(w.title) + " " + wide_to_utf8(w.exe_name));
            if (hay.find(needle) == std::string::npos) continue;
        }
        st->filtered.push_back(i);
        lv_add_row(st->lv, {w.title, w.exe_name, w.desktop_state}, static_cast<LPARAM>(i));
    }

    if (ListView_GetItemCount(st->lv) > 0) {
        ListView_SetItemState(st->lv, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    std::wstring msg = std::to_wstring(st->filtered.size()) + L" open window(s) listed." +
                       (st->vdm ? L" (Virtual Desktop API active)" : L"");
    SetWindowTextW(st->lbl_status, msg.c_str());
}

void reload_windows(DeskState* st) {
    st->all_wins.clear();
    EnumWindows(enum_top_windows, reinterpret_cast<LPARAM>(st));
    rebuild_filtered_list(st);
}

void send_win_ctrl_key(WORD vk) {
    INPUT inputs[6] = {};
    inputs[0].type = INPUT_KEYBOARD; inputs[0].ki.wVk = VK_LWIN;
    inputs[1].type = INPUT_KEYBOARD; inputs[1].ki.wVk = VK_CONTROL;
    inputs[2].type = INPUT_KEYBOARD; inputs[2].ki.wVk = vk;
    inputs[3].type = INPUT_KEYBOARD; inputs[3].ki.wVk = vk; inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[4].type = INPUT_KEYBOARD; inputs[4].ki.wVk = VK_CONTROL; inputs[4].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[5].type = INPUT_KEYBOARD; inputs[5].ki.wVk = VK_LWIN; inputs[5].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(6, inputs, sizeof(INPUT));
}

HWND selected_target_hwnd(DeskState* st) {
    int sel = ListView_GetNextItem(st->lv, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->filtered.size()) return nullptr;
    return st->all_wins[st->filtered[static_cast<size_t>(sel)]].hwnd;
}

void switch_to_selected(DeskState* st, HWND self_hwnd) {
    HWND target = selected_target_hwnd(st);
    if (!target || !IsWindow(target)) return;
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
    SetForegroundWindow(target);
    DestroyWindow(self_hwnd);
}

LRESULT CALLBACK desk_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DeskState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DeskState*>(cs->lpCreateParams);
            st->self_hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CoCreateInstance(kClsidVirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER,
                             kIidVirtualDesktopManager, reinterpret_cast<void**>(&st->vdm));

            CreateWindowExW(0, L"STATIC", L"Filter Open Windows:", WS_CHILD | WS_VISIBLE,
                14, 14, 130, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 148, 11, 370, 24,
                hwnd, reinterpret_cast<HMENU>(ID_DK_FILTER), st->hInst, nullptr);
            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh", WS_CHILD | WS_VISIBLE,
                526, 10, 86, 26, hwnd, reinterpret_cast<HMENU>(ID_DK_REFRESH), st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 44, 598, 250, hwnd, reinterpret_cast<HMENU>(ID_DK_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Window Title", 318);
            lv_add_column(st->lv, 1, L"Process", 140);
            lv_add_column(st->lv, 2, L"Desktop / State", 120);

            HWND b_sw  = CreateWindowExW(0, L"BUTTON", L"Switch To",    WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 14, 302, 100, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_SWITCH), st->hInst, nullptr);
            HWND b_min = CreateWindowExW(0, L"BUTTON", L"Minimize",     WS_CHILD | WS_VISIBLE, 120, 302, 90, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_MINIMIZE), st->hInst, nullptr);
            HWND b_cls = CreateWindowExW(0, L"BUTTON", L"Close Window", WS_CHILD | WS_VISIBLE, 216, 302, 104, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_CLOSEWIN), st->hInst, nullptr);

            // Virtual Desktop switcher row
            CreateWindowExW(0, L"STATIC", L"Virtual Desktops:", WS_CHILD | WS_VISIBLE, 14, 342, 108, 20, hwnd, nullptr, st->hInst, nullptr);
            HWND b_prev = CreateWindowExW(0, L"BUTTON", L"<< Prev Desktop", WS_CHILD | WS_VISIBLE, 124, 338, 128, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_PREV), st->hInst, nullptr);
            HWND b_next = CreateWindowExW(0, L"BUTTON", L"Next Desktop >>", WS_CHILD | WS_VISIBLE, 258, 338, 128, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_NEXT), st->hInst, nullptr);
            HWND b_new  = CreateWindowExW(0, L"BUTTON", L"+ New Desktop",   WS_CHILD | WS_VISIBLE, 392, 338, 118, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_NEW), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 374, 598, 20, hwnd, reinterpret_cast<HMENU>(ID_DK_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->edit_filter, L"Type part of a window title or program name to jump straight to it.");
            add_tooltip(tip, hwnd, b_sw,   L"Bring the selected window to the front (restoring it if minimized).");
            add_tooltip(tip, hwnd, b_min,  L"Minimize the selected window to the taskbar.");
            add_tooltip(tip, hwnd, b_cls,  L"Send a polite Close (WM_CLOSE) request to the selected window.");
            add_tooltip(tip, hwnd, b_ref,  L"Re-scan all currently open desktop windows.");
            add_tooltip(tip, hwnd, b_prev, L"Switch to the previous Windows Virtual Desktop (Win+Ctrl+Left).");
            add_tooltip(tip, hwnd, b_next, L"Switch to the next Windows Virtual Desktop (Win+Ctrl+Right).");
            add_tooltip(tip, hwnd, b_new,  L"Create a fresh Virtual Desktop (Win+Ctrl+D).");

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            reload_windows(st);
            SetFocus(st->edit_filter);
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_DK_LIST && nm->code == NM_DBLCLK) {
                switch_to_selected(st, hwnd);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == VK_RETURN) switch_to_selected(st, hwnd);
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_DK_FILTER && HIWORD(wp) == EN_CHANGE) {
                rebuild_filtered_list(st);
                return 0;
            }
            switch (id) {
                case ID_DK_REFRESH: reload_windows(st); break;
                case ID_DK_SWITCH:  switch_to_selected(st, hwnd); break;
                case ID_DK_MINIMIZE: {
                    HWND t = selected_target_hwnd(st);
                    if (t && IsWindow(t)) { ShowWindow(t, SW_MINIMIZE); reload_windows(st); }
                    break;
                }
                case ID_DK_CLOSEWIN: {
                    HWND t = selected_target_hwnd(st);
                    if (t && IsWindow(t)) { PostMessageW(t, WM_CLOSE, 0, 0); Sleep(100); reload_windows(st); }
                    break;
                }
                case ID_DK_PREV: send_win_ctrl_key(VK_LEFT);  DestroyWindow(hwnd); break;
                case ID_DK_NEXT: send_win_ctrl_key(VK_RIGHT); DestroyWindow(hwnd); break;
                case ID_DK_NEW:  send_win_ctrl_key('D');      DestroyWindow(hwnd); break;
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

int run_flyout_desktops(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = desk_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_DesktopsFlyout";
    RegisterClassExW(&wc);

    DeskState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST,
        wc.lpszClassName, L"Win32Bridge — Virtual Desktops & Window Switcher (Ctrl+Alt+T)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 642, 438, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Virtual Desktops & Window Switcher",
        L"Filter open desktop windows, switch focus or navigate Windows Virtual Desktops",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
