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

    // Top Quick-Start Header buttons
    ID_HDR_QUICK_ENABLE  = 110,
    ID_HDR_START_TRAY    = 111,
    ID_HDR_UWP_MGR       = 112,
    ID_HDR_BEGINNER_HELP = 113,

    // Tab 0: Launchpad buttons (200..230)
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
    const wchar_t* tooltip;
    int group_idx; // 0 = Settings, 1 = Flyouts, 2 = Apps
};

static const LaunchTile kLaunchTiles[] = {
    // Group 0: Settings Gap-Fill Applets (4x2 balanced grid)
    {L"Wi-Fi && Network",         "wifi",            L"ms-settings:network-wifi",
     L"Scan Wi-Fi networks, connect using WPA2/WPA3 passphrases, join hidden SSIDs, view IPv4 adapters, or open ncpa.cpl.\nReplaces: ms-settings:network-wifi", 0},
    {L"Sound && App Mixer",       "sound",           L"ms-settings:apps-volume",
     L"Adjust master volume and control individual app volumes or mute states using native Windows audio (WASAPI).\nReplaces: ms-settings:sound & apps-volume", 0},
    {L"Display && Night Light",   "display",         L"ms-settings:display",
     L"Switch monitor resolution/refresh rate and drag the Night Light warmth slider to reduce blue light instantly.\nReplaces: ms-settings:display & nightlight", 0},
    {L"Windows Update (WUA)",     "update",          L"ms-settings:windowsupdate",
     L"Check for Windows updates manually, inspect update history, or install pending updates using the classic WUA engine.\nReplaces: ms-settings:windowsupdate", 0},
    {L"Privacy Permissions",      "privacy",         L"ms-settings:privacy",
     L"Turn Camera, Microphone, Location, Contacts, and Advertising ID permissions on or off with clear checkboxes.\nReplaces: ms-settings:privacy-*", 0},
    {L"Bluetooth && Devices",     "bluetooth",       L"ms-settings:bluetooth",
     L"View paired Bluetooth devices and MAC addresses, remove old pairings, or jump straight to classic bthprops.cpl.\nReplaces: ms-settings:bluetooth", 0},
    {L"Apps && Startup",          "apps",            L"ms-settings:appsfeatures",
     L"Search installed desktop programs to uninstall them quickly, and remove unwanted Windows login Startup entries.\nReplaces: ms-settings:appsfeatures & startupapps", 0},
    {L"Power && Battery",         "__power__",       L"control.exe powercfg.cpl",
     L"Switch power plans, sleep timers, lid-close actions, and battery settings via classic Power Options (powercfg.cpl).\nReplaces: ms-settings:powersleep & batterysaver", 0},

    // Group 1: Shell Flyouts
    {L"Available Networks",       "flyout-net",      L"ms-availablenetworks:",
     L"Compact popup above the taskbar clock for quick Wi-Fi connecting/disconnecting.\nShortcut when Tray is running: Ctrl+Alt+N\nReplaces: ms-availablenetworks:", 1},
    {L"Quick Controls",           "flyout-controls", L"ms-actioncenter:",
     L"Fast popup with Master Volume, Screen Brightness, Night Light toggle, Sleep PC, and quick tool buttons.\nShortcut when Tray is running: Ctrl+Alt+A\nReplaces: ms-actioncenter:", 1},
    {L"Display Projection",       "flyout-project",  L"ms-projection:",
     L"Switch between PC screen only, Duplicate, Extend, or Second screen only with 1 click (or keys 1-4).\nShortcut when Tray is running: Ctrl+Alt+P\nReplaces: ms-projection:", 1},
    {L"Screen Clipper",           "flyout-clip",     L"ms-screenclip:",
     L"Drag across any part of your screen to copy a screenshot to the clipboard (hold Shift to save as PNG, press F for full screen).\nShortcut: Ctrl+Alt+S", 1},
    {L"Emoji && Symbols",         "flyout-emoji",    L"ms-inputapp:",
     L"Search and type emojis, arrows, math symbols, and currency signs directly into any active window.\nShortcut when Tray is running: Ctrl+Alt+E\nReplaces: ms-inputapp:", 1},

    // Group 2: Inbox App Replacements
    {L"Windows Defender",         "defender",        L"ms-windows-defender:",
     L"View Defender real-time status & signature versions via WMI, and run Quick Scans, Full Scans, or signature updates.\nReplaces: ms-windows-defender:", 2},
    {L"Clock && Timer",           "clock",           L"ms-clock:",
     L"Lightweight Stopwatch with lap recording, Countdown Timer with alert sound, and Local/UTC/World Clock.\nReplaces: ms-clock:", 2},
    {L"Package Store (winget)",   "store",           L"ms-windows-store:",
     L"Search, install, list, and upgrade Windows software via winget without needing the Microsoft Store or an account.\nReplaces: ms-windows-store:", 2},
    {L"Native Photo Viewer",      "photos",          L"ms-photos:",
     L"Instant image viewer for PNG, JPG, BMP, GIF, TIFF, and WebP with mouse-wheel zoom, fit, 90-degree rotate, and arrow-key browsing.\nReplaces: ms-photos:", 2},
    {L"Safe File Search",         "search",          L"search-ms:",
     L"Fast local folder search that strictly blocks dangerous remote SMB/UNC phishing links hidden in search-ms: URIs.\nReplaces: search-ms:", 2},
    {L"Classic Control Panel",    "__cpl__",         L"control.exe",
     L"Opens the classic Windows Control Panel directly (control.exe) for legacy system tools.", 2},
};

struct HubState {
    HINSTANCE hInst = nullptr;
    HWND tip = nullptr;
    HWND tab = nullptr;
    HWND status = nullptr;
    HFONT title_font = nullptr;
    HBRUSH header_brush = nullptr;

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

    ~HubState() {
        if (title_font) DeleteObject(title_font);
        if (header_brush) DeleteObject(header_brush);
    }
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
                       std::to_wstring(routes.size()) + L" ms-* routes. Double-click any row to test-launch it.";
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
            s.redirected_to_bridge ? L"Win32Bridge (Active)" : L"Windows Default",
            s.current_command
        });
    }
    std::wstring msg = std::to_wstring(active) + L" / " + std::to_wstring(items.size()) +
                       L" ms-* schemes routed via Win32Bridge. Hover any button for beginner tips.";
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

void show_beginner_guide(HWND hwnd) {
    MessageBoxW(hwnd,
        L"Welcome to Win32Bridge v1.3.0!\n\n"
        L"WHAT DOES THIS DO?\n"
        L"Windows 8, 10, and 11 use special 'ms-*:' links (like ms-settings:display) to open slow modern UWP apps and flyouts. "
        L"Win32Bridge replaces them with fast, classic native Win32 tools.\n\n"
        L"HOW TO GET STARTED (4 EASY STEPS):\n"
        L"1. Try any tool right here on the Launchpad tab — nothing on your PC is changed yet!\n"
        L"2. Click 'Quick Enable' to redirect Windows ms-* links to Win32Bridge for your user account (a backup is saved automatically).\n"
        L"3. Click 'Start Tray' to add a handy taskbar icon and enable quick hotkeys:\n"
        L"     Ctrl+Alt+A = Quick Controls   |   Ctrl+Alt+N = Wi-Fi Flyout\n"
        L"     Ctrl+Alt+S = Screen Clipper   |   Ctrl+Alt+P = Display Projection\n"
        L"     Ctrl+Alt+E = Emoji Picker     |   Ctrl+Alt+W = Open This Hub\n"
        L"4. Optional: Click 'UWP Manager' to Rename (.w32b_disabled), Disable (IFEO/Services), or Remove UWP apps — with 1-click Restore All!\n\n"
        L"100% REVERSIBLE:\n"
        L"Go to 'Setup, Registry & Restore' or 'UWP Manager' anytime to restore Windows defaults cleanly.",
        L"Win32Bridge — Beginner Guide", MB_OK | MB_ICONINFORMATION);
}

LRESULT CALLBACK hub_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<HubState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<HubState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            load_config_file(get_config_path_utf8(), st->cfg);

            st->tip = create_tooltip(st->hInst, hwnd);
            st->header_brush = CreateSolidBrush(RGB(238, 245, 253));
            st->title_font = CreateFontW(-19, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            // --- Top Beginner Welcome & Quick-Start Header ---
            HWND lbl_title = CreateWindowExW(0, L"STATIC", L"Win32Bridge — Classic Win32 Control Center",
                WS_CHILD | WS_VISIBLE, 16, 10, 415, 26, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"STATIC",
                L"Hover any button for a beginner tip. Zero UWP, zero WebView2, 100% reversible.",
                WS_CHILD | WS_VISIBLE, 16, 39, 425, 20, hwnd, nullptr, st->hInst, nullptr);

            HWND btn_qenable = CreateWindowExW(0, L"BUTTON", L"Quick Enable",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 446, 18, 112, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_QUICK_ENABLE), st->hInst, nullptr);
            HWND btn_qtray = CreateWindowExW(0, L"BUTTON", L"Start Tray",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 565, 18, 100, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_START_TRAY), st->hInst, nullptr);
            HWND btn_quwp = CreateWindowExW(0, L"BUTTON", L"UWP Manager...",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 672, 18, 126, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_UWP_MGR), st->hInst, nullptr);
            HWND btn_qhelp = CreateWindowExW(0, L"BUTTON", L"Beginner Guide (?)",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 805, 18, 118, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_BEGINNER_HELP), st->hInst, nullptr);

            add_tooltip(st->tip, hwnd, btn_qenable,
                L"One-click setup: registers Win32Bridge for ms-settings:, taskbar flyouts, and inbox apps (current user only). Automatically saves a backup snapshot first.");
            add_tooltip(st->tip, hwnd, btn_qtray,
                L"Starts the tiny Win32Bridge icon in your taskbar tray and lets clicking Win10/11 Quick Settings or Clock open Win32Bridge directly. Hold Shift while clicking to bypass.");
            add_tooltip(st->tip, hwnd, btn_quwp,
                L"Rename (.w32b_disabled), Disable (IFEO/Services/Policies), Remove (Appx), or 1-click Restore all 42 Windows 8-11 UWP components.");
            add_tooltip(st->tip, hwnd, btn_qhelp,
                L"New to Win32Bridge? Click for a plain-English overview, hotkey cheat sheet, and how to undo changes anytime.");

            // --- Main Tab Control ---
            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 74, 910, 526, hwnd, reinterpret_cast<HMENU>(ID_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. Launchpad (Beginner Friendly)");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. All ms-* Protocol Routes (170+)");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"3. Setup, Registry && Restore");
            TabCtrl_InsertItem(st->tab, 2, &ti);

            st->status = CreateWindowExW(0, STATUSCLASSNAMEW,
                L"Win32Bridge v1.3.0 — Tip: Hover over any button to see a beginner explanation.",
                WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(ID_STATUS), st->hInst, nullptr);

            // --- Tab 0: Categorized Beginner Launchpad ---
            HWND grp0 = CreateWindowExW(0, L"BUTTON", L"System && Settings  (Replaces Windows Settings app)",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 26, 108, 882, 166, hwnd, nullptr, st->hInst, nullptr);
            HWND grp1 = CreateWindowExW(0, L"BUTTON", L"Quick Popups  (Replaces Windows 10/11 Taskbar Flyouts)",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 26, 284, 882, 110, hwnd, nullptr, st->hInst, nullptr);
            HWND grp2 = CreateWindowExW(0, L"BUTTON", L"Classic Built-in Apps  (Replaces Microsoft Store / UWP Apps)",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 26, 404, 882, 180, hwnd, nullptr, st->hInst, nullptr);
            st->tab0_ctrls.push_back(grp0);
            st->tab0_ctrls.push_back(grp1);
            st->tab0_ctrls.push_back(grp2);

            int g_counts[3] = {0, 0, 0};
            const int g_top[3] = {132, 308, 428};
            const int g_cols[3] = {4, 5, 3};
            const int g_bw[3] = {202, 162, 274};
            const int g_bh[3] = {54, 68, 56};
            const int g_gapx[3] = {14, 11, 16};
            const int g_gapy[3] = {14, 12, 16};

            const int count = static_cast<int>(sizeof(kLaunchTiles) / sizeof(kLaunchTiles[0]));
            for (int i = 0; i < count; ++i) {
                int g = kLaunchTiles[i].group_idx;
                int idx_in_g = g_counts[g]++;
                int r = idx_in_g / g_cols[g];
                int c = idx_in_g % g_cols[g];
                int x = 42 + c * (g_bw[g] + g_gapx[g]);
                int y = g_top[g] + r * (g_bh[g] + g_gapy[g]);

                HWND btn = CreateWindowExW(0, L"BUTTON", kLaunchTiles[i].label,
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | BS_MULTILINE,
                    x, y, g_bw[g], g_bh[g],
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_BASE + i)), st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, btn, kLaunchTiles[i].tooltip);
                st->tab0_ctrls.push_back(btn);
            }

            // --- Tab 1: Routes Table ---
            HWND flbl = CreateWindowExW(0, L"STATIC", L"Search any ms-* URI or keyword:",
                WS_CHILD, 28, 114, 200, 22, hwnd, nullptr, st->hInst, nullptr);
            st->route_filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | ES_AUTOHSCROLL, 232, 111, 498, 24,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_FILTER), st->hInst, nullptr);
            HWND btn_launch = CreateWindowExW(0, L"BUTTON", L"Test Launch URI",
                WS_CHILD | BS_PUSHBUTTON, 742, 110, 162, 26,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LAUNCH), st->hInst, nullptr);
            st->route_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 144, 876, 442, hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->route_list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->route_list, 0, L"URI Route", 250);
            lv_add_column(st->route_list, 1, L"Category", 115);
            lv_add_column(st->route_list, 2, L"Handler Type", 115);
            lv_add_column(st->route_list, 3, L"Win32 Target", 190);
            lv_add_column(st->route_list, 4, L"Description", 185);

            add_tooltip(st->tip, hwnd, st->route_filter,
                L"Type keywords like 'wifi', 'sound', 'update', 'edge', or 'msdt' to filter all 170+ Windows URI routes.");
            add_tooltip(st->tip, hwnd, btn_launch,
                L"Runs the highlighted URI through msdispatch.exe so you can test exactly what opens.");
            st->tab1_ctrls = {flbl, st->route_filter, btn_launch, st->route_list};

            // --- Tab 2: Registry Manager ---
            auto mk_chk = [&](int id, const wchar_t* text, const wchar_t* help, int x, int y, int w, bool checked) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_AUTOCHECKBOX,
                    x, y, w, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                SendMessageW(h, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
                add_tooltip(st->tip, hwnd, h, help);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            st->chk_settings = mk_chk(ID_CHK_SETTINGS, L"Redirect Windows Settings (ms-settings:)",
                L"Routes 120+ ms-settings: links to classic Control Panel applets and Win32Bridge native dialogs.", 28, 112, 310, st->cfg.redirect_settings);
            st->chk_flyouts  = mk_chk(ID_CHK_FLYOUTS,  L"Redirect Shell Flyouts (Network, Quick Controls, ScreenClip)",
                L"Routes taskbar flyout URIs (ms-availablenetworks:, ms-actioncenter:, ms-projection:, ms-screenclip:, ms-inputapp:) to instant Win32 popups.", 355, 112, 420, st->cfg.redirect_flyouts);
            st->chk_inbox    = mk_chk(ID_CHK_INBOX,    L"Redirect Inbox Apps (Defender, Clock, Store, Photos, Search)",
                L"Replaces UWP inbox app URIs with fast native Win32 equivalents and blocks remote search-ms: phishing links.", 28, 138, 415, st->cfg.redirect_inbox_apps);
            st->chk_edge     = mk_chk(ID_CHK_EDGE,     L"Redirect microsoft-edge: links to my real default browser",
                L"Stops Windows Search and widgets from forcing Microsoft Edge — opens links in Firefox, Chrome, Brave, or your default browser instead.", 455, 138, 420, st->cfg.redirect_edge);
            st->chk_bloat    = mk_chk(ID_CHK_BLOAT,    L"Block Bloat && Risk Schemes (ms-msdt:, Widgets, Copilot)",
                L"Safely neuters the ms-msdt: Follina attack vector plus Tips, Feedback Hub, Widgets, and Copilot nag links.", 28, 164, 415, st->cfg.block_bloat_and_risk);
            st->chk_log      = mk_chk(ID_CHK_LOG,      L"Log blocked URIs to %APPDATA%\\Win32Bridge\\blocked.log",
                L"Optional: records whenever Windows or an app tries to launch a blocked scheme so you can inspect it.", 455, 164, 420, st->cfg.log_blocked_uris);

            auto mk_btn = [&](int id, const wchar_t* text, const wchar_t* help, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_PUSHBUTTON,
                    x, y, w, 30, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, h, help);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            mk_btn(ID_BTN_INSTALL,     L"Apply && Install HKCU Handlers",
                   L"Saves a backup snapshot first, then enables the checked protocol groups above for your user account (no Admin needed).", 28, 198, 225);
            mk_btn(ID_BTN_UNINSTALL,   L"Restore Windows Defaults",
                   L"Cleanly removes all Win32Bridge registry overrides so Windows goes back to stock behavior immediately.", 265, 198, 195);
            mk_btn(ID_BTN_EXPORT,      L"Export .reg File...",
                   L"Saves a standard Windows Registry (.reg) script you can review in Notepad or deploy to other PCs.", 472, 198, 155);
            mk_btn(ID_BTN_REFRESH_REG, L"Refresh Status",
                   L"Re-reads the Windows Registry to show which ms-* protocols are currently handled by Win32Bridge.", 639, 198, 130);

            st->reg_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 238, 876, 348, hwnd, reinterpret_cast<HMENU>(ID_REG_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->reg_list, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->reg_list, 0, L"Protocol Scheme", 185);
            lv_add_column(st->reg_list, 1, L"Group", 110);
            lv_add_column(st->reg_list, 2, L"Status", 145);
            lv_add_column(st->reg_list, 3, L"Active Registry Handler", 415);
            st->tab2_ctrls.push_back(st->reg_list);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(lbl_title, WM_SETFONT, reinterpret_cast<WPARAM>(st->title_font), TRUE);
            SendMessageW(grp0, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(grp1, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(grp2, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            populate_routes(st, "");
            populate_registry_status(st);
            show_tab(st, 0);
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT cr = {};
            GetClientRect(hwnd, &cr);
            RECT hdr = {0, 0, cr.right, 68};
            FillRect(dc, &hdr, st->header_brush);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(195, 212, 232));
            HGDIOBJ oldp = SelectObject(dc, pen);
            MoveToEx(dc, 0, 67, nullptr);
            LineTo(dc, cr.right, 67);
            SelectObject(dc, oldp);
            DeleteObject(pen);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            RECT r = {};
            GetWindowRect(ctrl, &r);
            POINT pt = {r.left, r.top};
            ScreenToClient(hwnd, &pt);
            if (pt.y < 66) {
                SetBkColor(hdc, RGB(238, 245, 253));
                SetTextColor(hdc, pt.y < 30 ? RGB(18, 52, 96) : RGB(68, 86, 108));
                return reinterpret_cast<LRESULT>(st->header_brush);
            }
            break;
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
            if (id == ID_HDR_BEGINNER_HELP) {
                show_beginner_guide(hwnd);
                return 0;
            }
            if (id == ID_HDR_UWP_MGR) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp");
                return 0;
            }
            if (id == ID_HDR_START_TRAY) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--tray");
                SendMessageW(st->status, SB_SETTEXTW, 0,
                             reinterpret_cast<LPARAM>(L"Taskbar Tray Companion started (look near your clock; hotkeys Ctrl+Alt+A/N/S/P/E/W active)."));
                return 0;
            }
            if (id == ID_HDR_QUICK_ENABLE || id == ID_BTN_INSTALL) {
                sync_config_from_checks(st);
                int count = 0;
                std::wstring msg;
                std::wstring dispatch_exe = get_exe_dir() + L"\\msdispatch.exe";
                install_protocol_handlers(dispatch_exe, st->cfg, count, msg);
                populate_registry_status(st);
                MessageBoxW(hwnd, msg.c_str(), L"Win32Bridge Quick Setup", MB_OK | MB_ICONINFORMATION);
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
                } else if (std::string(tile.applet_id) == "__power__") {
                    launch_shell_command(L"control.exe powercfg.cpl");
                } else {
                    launch_sibling_exe(L"Win32Bridge.exe",
                                       L"--applet " + utf8_to_wide(tile.applet_id) +
                                       L" --uri \"" + tile.uri_hint + L"\"");
                }
                return 0;
            }
            if (id == ID_BTN_UNINSTALL) {
                int count = 0;
                std::wstring msg;
                uninstall_protocol_handlers(count, msg);
                populate_registry_status(st);
                MessageBoxW(hwnd, msg.c_str(), L"Win32Bridge Restore", MB_OK | MB_ICONINFORMATION);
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
        0, wc.lpszClassName, L"Win32Bridge v1.3.0 — Classic Win32 Control Center",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 950, 666,
        nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
