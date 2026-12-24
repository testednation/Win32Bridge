#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/registry.h"
#include "w32b/routes.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum HubCtrlId {
    ID_TAB = 100,
    ID_STATUS = 101,

    // Tab 0: Launchpad buttons (200..225)
    ID_BTN_BASE = 200,

    // Tab 1: Routes Explorer
    ID_ROUTE_FILTER = 300,
    ID_ROUTE_LIST = 301,
    ID_ROUTE_LAUNCH = 302,

    // Tab 2: Registry & Protocol Manager
    ID_CHK_SETTINGS = 400,
    ID_CHK_FLYOUTS = 401,
    ID_CHK_INBOX = 402,
    ID_CHK_EDGE = 403,
    ID_CHK_BLOAT = 404,
    ID_CHK_LOG = 405,
    ID_BTN_INSTALL = 410,
    ID_BTN_UNINSTALL = 411,
    ID_BTN_EXPORT = 412,
    ID_BTN_REFRESH_REG = 413,
    ID_REG_LIST = 414,
};

struct LaunchTile {
    const wchar_t* label;
    const char* applet_id;
    const wchar_t* uri_hint;
};

static const LaunchTile kLaunchTiles[] = {
    // Settings Gap-Fill Applets
    {L"Wi-Fi & Network (WLANAPI)",        "wifi",            L"ms-settings:network-wifi"},
    {L"Sound & App Mixer (WASAPI)",       "sound",           L"ms-settings:apps-volume"},
    {L"Display, Refresh & Night Light",   "display",         L"ms-settings:display"},
    {L"Windows Update (Classic WUA)",     "update",          L"ms-settings:windowsupdate"},
    {L"Privacy & ConsentStore",           "privacy",         L"ms-settings:privacy"},
    {L"Bluetooth & Devices",              "bluetooth",       L"ms-settings:bluetooth"},
    {L"Installed Apps & Startup",         "apps",            L"ms-settings:appsfeatures"},
    // Shell Flyouts
    {L"Flyout: Available Networks",       "flyout-net",      L"ms-availablenetworks:"},
    {L"Flyout: Quick Controls",           "flyout-controls", L"ms-actioncenter:"},
    {L"Flyout: Display Projection",       "flyout-project",  L"ms-projection:"},
    {L"Flyout: Screen Clipper",           "flyout-clip",     L"ms-screenclip:"},
    {L"Flyout: Emoji & Symbol Picker",    "flyout-emoji",    L"ms-inputapp:"},
    // Inbox App Replacements
    {L"App: Windows Defender (WMI)",      "defender",        L"ms-windows-defender:"},
    {L"App: Clock, Timer & Stopwatch",    "clock",           L"ms-clock:"},
    {L"App: Package Store (winget)",      "store",           L"ms-windows-store:"},
    {L"App: Native WIC Photo Viewer",     "photos",          L"ms-photos:"},
    {L"App: Safe Local File Search",      "search",          L"search-ms:"},
    // Classic CPL shortcut
    {L"Classic Control Panel",            "__cpl__",         L"control.exe"},
};

struct HubState {
    HINSTANCE hInst = nullptr;
    HWND tab = nullptr;
    HWND status = nullptr;

    std::vector<HWND> tab0_ctrls;
    std::vector<HWND> tab1_ctrls;
    std::vector<HWND> tab2_ctrls;

    HWND route_filter = nullptr;
    HWND route_list = nullptr;
    HWND reg_list = nullptr;

    HWND chk_settings = nullptr;
    HWND chk_flyouts = nullptr;
    HWND chk_inbox = nullptr;
    HWND chk_edge = nullptr;
    HWND chk_bloat = nullptr;
    HWND chk_log = nullptr;

    UserConfig cfg;
};

void show_tab(HubState* st, int idx) {
    auto toggle = [](const std::vector<HWND>& v, bool show) {
        for (HWND h : v) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    };
    toggle(st->tab0_ctrls, idx == 0);
    toggle(st->tab1_ctrls, idx == 1);
    toggle(st->tab2_ctrls, idx == 2);
}

void populate_routes(HubState* st, const std::string& filter_lower) {
    ListView_DeleteAllItems(st->route_list);
    const auto& routes = builtin_routes();
    int shown = 0;
    for (size_t i = 0; i < routes.size(); ++i) {
        const auto& r = routes[i];
        std::string full_uri = std::string(r.scheme) + ":" + r.target;
        if (!filter_lower.empty()) {
            std::string hay = to_lower_ascii(full_uri + " " + r.action + " " + r.category + " " + r.description);
            if (hay.find(filter_lower) == std::string::npos) continue;
        }
        lv_add_row(st->route_list, {
            utf8_to_wide(full_uri),
            utf8_to_wide(r.category),
            utf8_to_wide(route_kind_name(r.kind)),
            utf8_to_wide(r.action),
            utf8_to_wide(r.description)
        }, static_cast<LPARAM>(i));
        ++shown;
    }
    std::wstring msg = L"Showing " + std::to_wstring(shown) + L" of " +
                       std::to_wstring(routes.size()) + L" built-in ms-* URI routes.";
    SendMessageW(st->status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
}

void populate_registry_status(HubState* st) {
    ListView_DeleteAllItems(st->reg_list);
    std::wstring dispatch_exe = get_exe_dir() + L"\\msdispatch.exe";
    auto items = inspect_protocol_statuses(dispatch_exe);
    int active = 0;
    for (const auto& s : items) {
        if (s.redirected_to_bridge) ++active;
        lv_add_row(st->reg_list, {
            utf8_to_wide(s.scheme + ":"),
            utf8_to_wide(protocol_group_name(s.group)),
            s.redirected_to_bridge ? L"Win32Bridge" : L"Windows Default",
            s.current_command
        });
    }
    std::wstring msg = std::to_wstring(active) + L" / " + std::to_wstring(items.size()) +
                       L" ms-* schemes currently routed through Win32Bridge.";
    SendMessageW(st->status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
}

void sync_config_from_checks(HubState* st) {
    st->cfg.redirect_settings = (SendMessageW(st->chk_settings, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_flyouts = (SendMessageW(st->chk_flyouts, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_inbox_apps = (SendMessageW(st->chk_inbox, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_edge = (SendMessageW(st->chk_edge, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.block_bloat_and_risk = (SendMessageW(st->chk_bloat, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.log_blocked_uris = (SendMessageW(st->chk_log, BM_GETCHECK, 0, 0) == BST_CHECKED);
    save_config_file(get_config_path_utf8(), st->cfg);
}

void launch_selected_route(HubState* st) {
    int sel = ListView_GetNextItem(st->route_list, -1, LVNI_SELECTED);
    if (sel < 0) return;
    LVITEMW item = {};
    item.mask = LVIF_PARAM;
    item.iItem = sel;
    if (!ListView_GetItem(st->route_list, &item)) return;
    size_t idx = static_cast<size_t>(item.lParam);
    const auto& routes = builtin_routes();
    if (idx >= routes.size()) return;
    const auto& r = routes[idx];
    std::string target = (std::string(r.target) == "*") ? "" : r.target;
    std::wstring uri = utf8_to_wide(std::string(r.scheme) + ":" + target);
    launch_sibling_exe(L"msdispatch.exe", L"\"" + uri + L"\"");
}

LRESULT CALLBACK hub_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<HubState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<HubState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            load_config_file(get_config_path_utf8(), st->cfg);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                                      WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                                      10, 10, 860, 520, hwnd, reinterpret_cast<HMENU>(ID_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"Native Win32 Launchpad");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"ms-* Protocol Routes (170+)");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"Registry Installer & Status");
            TabCtrl_InsertItem(st->tab, 2, &ti);

            st->status = CreateWindowExW(0, STATUSCLASSNAMEW, L"Ready — Win32Bridge v1.0.0",
                                         WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                         0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(ID_STATUS), st->hInst, nullptr);

            // --- Tab 0: Launchpad Grid ---
            HWND hdr0 = CreateWindowExW(0, L"STATIC",
                L"Pure Win32 Replacements for Windows 8-11 ms-* Settings, Flyouts & Inbox Apps (Zero UWP / Zero WebView2):",
                WS_CHILD | WS_VISIBLE, 26, 48, 820, 22, hwnd, nullptr, st->hInst, nullptr);
            st->tab0_ctrls.push_back(hdr0);

            const int cols = 3;
            const int bw = 264;
            const int bh = 54;
            const int gap_x = 14;
            const int gap_y = 12;
            const int start_x = 26;
            const int start_y = 80;
            const int count = static_cast<int>(sizeof(kLaunchTiles) / sizeof(kLaunchTiles[0]));
            for (int i = 0; i < count; ++i) {
                int r = i / cols;
                int c = i % cols;
                HWND btn = CreateWindowExW(0, L"BUTTON", kLaunchTiles[i].label,
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_MULTILINE,
                    start_x + c * (bw + gap_x), start_y + r * (bh + gap_y), bw, bh,
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_BASE + i)), st->hInst, nullptr);
                st->tab0_ctrls.push_back(btn);
            }

            // --- Tab 1: Routes Table ---
            HWND flbl = CreateWindowExW(0, L"STATIC", L"Filter URI / Category / Action:",
                WS_CHILD, 26, 50, 190, 22, hwnd, nullptr, st->hInst, nullptr);
            st->route_filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | ES_AUTOHSCROLL, 220, 47, 460, 24,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_FILTER), st->hInst, nullptr);
            HWND btn_launch = CreateWindowExW(0, L"BUTTON", L"Test Launch URI",
                WS_CHILD | BS_PUSHBUTTON, 695, 46, 155, 26,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LAUNCH), st->hInst, nullptr);
            st->route_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                26, 80, 824, 434, hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->route_list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->route_list, 0, L"URI Route", 240);
            lv_add_column(st->route_list, 1, L"Category", 105);
            lv_add_column(st->route_list, 2, L"Handler Type", 110);
            lv_add_column(st->route_list, 3, L"Win32 Target", 180);
            lv_add_column(st->route_list, 4, L"Description", 180);
            st->tab1_ctrls = {flbl, st->route_filter, btn_launch, st->route_list};

            // --- Tab 2: Registry Manager ---
            auto mk_chk = [&](int id, const wchar_t* text, int x, int y, int w, bool checked) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_AUTOCHECKBOX,
                    x, y, w, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                SendMessageW(h, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            st->chk_settings = mk_chk(ID_CHK_SETTINGS, L"Redirect ms-settings: (120+ pages)", 26, 48, 250, st->cfg.redirect_settings);
            st->chk_flyouts  = mk_chk(ID_CHK_FLYOUTS,  L"Redirect Shell Flyouts (Network, ActionCenter, ScreenClip...)", 290, 48, 360, st->cfg.redirect_flyouts);
            st->chk_inbox    = mk_chk(ID_CHK_INBOX,    L"Redirect Inbox Apps (Defender, Clock, Store, Photos, Search)", 26, 74, 370, st->cfg.redirect_inbox_apps);
            st->chk_edge     = mk_chk(ID_CHK_EDGE,     L"Redirect microsoft-edge: to default Win32 browser", 410, 74, 330, st->cfg.redirect_edge);
            st->chk_bloat    = mk_chk(ID_CHK_BLOAT,    L"Block Bloat & Risk Schemes (ms-msdt:, ms-widgets:, ms-copilot:)", 26, 100, 410, st->cfg.block_bloat_and_risk);
            st->chk_log      = mk_chk(ID_CHK_LOG,      L"Log blocked URIs to %APPDATA%\\Win32Bridge\\blocked.log", 450, 100, 380, st->cfg.log_blocked_uris);

            auto mk_btn = [&](int id, const wchar_t* text, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_PUSHBUTTON,
                    x, y, w, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            mk_btn(ID_BTN_INSTALL,     L"Install HKCU Handlers (Backup + Apply)", 26, 134, 240);
            mk_btn(ID_BTN_UNINSTALL,   L"Restore Windows Defaults",               278, 134, 185);
            mk_btn(ID_BTN_EXPORT,      L"Export .reg File...",                    475, 134, 150);
            mk_btn(ID_BTN_REFRESH_REG, L"Refresh Status",                         637, 134, 125);

            st->reg_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                26, 174, 824, 340, hwnd, reinterpret_cast<HMENU>(ID_REG_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->reg_list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->reg_list, 0, L"Protocol Scheme", 180);
            lv_add_column(st->reg_list, 1, L"Group", 105);
            lv_add_column(st->reg_list, 2, L"Status", 120);
            lv_add_column(st->reg_list, 3, L"Active Registry Handler", 400);
            st->tab2_ctrls.push_back(st->reg_list);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(hdr0, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            populate_routes(st, "");
            populate_registry_status(st);
            show_tab(st, 0);
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_TAB && nm->code == TCN_SELCHANGE) {
                int sel = TabCtrl_GetCurSel(st->tab);
                show_tab(st, sel);
                if (sel == 2) populate_registry_status(st);
            } else if (nm->idFrom == ID_ROUTE_LIST && nm->code == NM_DBLCLK) {
                launch_selected_route(st);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);

            if (id == ID_ROUTE_FILTER && code == EN_CHANGE) {
                wchar_t buf[256] = {};
                GetWindowTextW(st->route_filter, buf, 255);
                populate_routes(st, to_lower_ascii(wide_to_utf8(buf)));
                return 0;
            }
            if (id == ID_ROUTE_LAUNCH) {
                launch_selected_route(st);
                return 0;
            }
            if (id >= ID_BTN_BASE && id < ID_BTN_BASE + static_cast<int>(sizeof(kLaunchTiles) / sizeof(kLaunchTiles[0]))) {
                const auto& tile = kLaunchTiles[id - ID_BTN_BASE];
                if (std::string(tile.applet_id) == "__cpl__") {
                    launch_shell_command(L"control.exe");
                } else {
                    launch_sibling_exe(L"Win32Bridge.exe",
                                       L"--applet " + utf8_to_wide(tile.applet_id) +
                                       L" --uri \"" + tile.uri_hint + L"\"");
                }
                return 0;
            }
            if (id == ID_BTN_INSTALL) {
                sync_config_from_checks(st);
                int count = 0;
                std::wstring msg;
                std::wstring dispatch_exe = get_exe_dir() + L"\\msdispatch.exe";
                install_protocol_handlers(dispatch_exe, st->cfg, count, msg);
                populate_registry_status(st);
                MessageBoxW(hwnd, msg.c_str(), L"Win32Bridge Installer", MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            if (id == ID_BTN_UNINSTALL) {
                int count = 0;
                std::wstring msg;
                uninstall_protocol_handlers(count, msg);
                populate_registry_status(st);
                MessageBoxW(hwnd, msg.c_str(), L"Win32Bridge Uninstaller", MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            if (id == ID_BTN_EXPORT) {
                sync_config_from_checks(st);
                wchar_t file[MAX_PATH] = L"win32bridge_handlers.reg";
                OPENFILENAMEW ofn = {};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = hwnd;
                ofn.lpstrFilter = L"Registry Files (*.reg)\0*.reg\0All Files (*.*)\0*.*\0";
                ofn.lpstrFile = file;
                ofn.nMaxFile = MAX_PATH;
                ofn.lpstrDefExt = L"reg";
                ofn.Flags = OFN_OVERWRITEPROMPT;
                if (GetSaveFileNameW(&ofn)) {
                    std::wstring dispatch_exe = get_exe_dir() + L"\\msdispatch.exe";
                    if (export_registry_file(file, dispatch_exe, st->cfg, false)) {
                        MessageBoxW(hwnd, L"Registry file exported successfully.", L"Win32Bridge", MB_OK | MB_ICONINFORMATION);
                    }
                }
                return 0;
            }
            if (id == ID_BTN_REFRESH_REG) {
                populate_registry_status(st);
                return 0;
            }
            break;
        }

        case WM_SIZE:
            if (st && st->status) SendMessageW(st->status, WM_SIZE, 0, 0);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_hub_window(HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hub_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_HubWindow";
    RegisterClassExW(&wc);

    HubState st;
    st.hInst = hInst;

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"Win32Bridge — Classic Win32 Control Center & ms-* Protocol Suite",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 896, 595,
        nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
