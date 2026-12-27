#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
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

// ============================================================================
// Modal Custom Route Override Editor Dialog (for Tab 1: Routes Explorer)
// ============================================================================

enum OvCtrl {
    ID_OV_ACTION = 5101,
    ID_OV_BROWSE = 5102,
    ID_OV_BLOCK  = 5103,
    ID_OV_RESET  = 5104,
    ID_OV_SAVE   = 5105,
    ID_OV_CANCEL = 5106,
};

struct OvDlgState {
    HINSTANCE hInst = nullptr;
    std::wstring route_key;
    std::wstring init_action;
    std::wstring out_action;
    bool accepted = false;
    bool reset_default = false;
    bool closed = false;
    HWND edit_action = nullptr;
};

LRESULT CALLBACK ov_dlg_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<OvDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<OvDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            apply_app_icon(st->hInst, hwnd);

            std::wstring hdr = L"Custom Override for Route:  " + st->route_key;
            HWND h1 = CreateWindowExW(0, L"STATIC", hdr.c_str(), WS_CHILD | WS_VISIBLE,
                14, 12, 460, 22, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"STATIC",
                L"Enter a Win32 command (use %1 for full URI), 'applet:<id>', or 'block':",
                WS_CHILD | WS_VISIBLE, 14, 38, 460, 20, hwnd, nullptr, st->hInst, nullptr);

            st->edit_action = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->init_action.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 14, 62, 366, 24,
                hwnd, reinterpret_cast<HMENU>(ID_OV_ACTION), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Browse .exe...", WS_CHILD | WS_VISIBLE,
                386, 61, 90, 26, hwnd, reinterpret_cast<HMENU>(ID_OV_BROWSE), st->hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Set to 'block'",   WS_CHILD | WS_VISIBLE, 14, 98, 108, 28, hwnd, reinterpret_cast<HMENU>(ID_OV_BLOCK), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Reset Default",    WS_CHILD | WS_VISIBLE, 128, 98, 112, 28, hwnd, reinterpret_cast<HMENU>(ID_OV_RESET), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Save Override",    WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 280, 98, 106, 28, hwnd, reinterpret_cast<HMENU>(ID_OV_SAVE), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Cancel",           WS_CHILD | WS_VISIBLE, 394, 98, 82, 28, hwnd, reinterpret_cast<HMENU>(ID_OV_CANCEL), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(h1, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SetFocus(st->edit_action);
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_OV_BROWSE: {
                    wchar_t file[MAX_PATH] = {};
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                    if (GetOpenFileNameW(&ofn)) {
                        std::wstring cmd = L"\"" + std::wstring(file) + L"\" \"%1\"";
                        SetWindowTextW(st->edit_action, cmd.c_str());
                    }
                    break;
                }
                case ID_OV_BLOCK:
                    SetWindowTextW(st->edit_action, L"block");
                    break;
                case ID_OV_RESET:
                    st->reset_default = true;
                    st->accepted = true;
                    DestroyWindow(hwnd);
                    break;
                case ID_OV_SAVE: {
                    wchar_t buf[512] = {};
                    GetWindowTextW(st->edit_action, buf, 511);
                    st->out_action = buf;
                    st->accepted = true;
                    DestroyWindow(hwnd);
                    break;
                }
                case ID_OV_CANCEL:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;

        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            st->closed = true;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool prompt_route_override_dialog(HINSTANCE hInst, HWND parent,
                                  const std::wstring& route_key,
                                  const std::wstring& cur_action,
                                  std::wstring& out_action,
                                  bool& out_reset_default) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ov_dlg_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_RouteOverrideDlg";
    RegisterClassExW(&wc);

    OvDlgState st;
    st.hInst = hInst;
    st.route_key = route_key;
    st.init_action = cur_action;

    if (parent) EnableWindow(parent, FALSE);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        wc.lpszClassName, L"Edit Custom Route Override",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 502, 174, parent, nullptr, hInst, &st);
    center_window(dlg);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);

    MSG msg = {};
    while (!st.closed && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (parent) {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    if (!st.accepted) return false;
    out_action = st.out_action;
    out_reset_default = st.reset_default;
    return true;
}

// ============================================================================
// Colorful Beginner Simple Mode Cards (BS_OWNERDRAW)
// ============================================================================

struct SimpleCard {
    const wchar_t* badge;
    const wchar_t* title;
    const wchar_t* subtitle;
    const char* applet_id;
    const wchar_t* uri_hint;
    const wchar_t* tooltip;
    COLORREF accent;
    COLORREF bg;
    COLORREF border;
};

static const SimpleCard kSimpleCards[] = {
    {L"WI-FI", L"Wi-Fi & Internet", L"Connect to Wi-Fi networks\nor fix Windows 11 Wi-Fi scan",
     "wifi", L"ms-settings:network-wifi",
     L"Scan nearby Wi-Fi networks, connect easily, or fix Windows 11 24H2 Location blocking in 1 click.",
     RGB(0, 103, 192), RGB(255, 255, 255), RGB(222, 228, 236)},

    {L"AUDIO", L"Sound & Volume", L"Switch speakers or headphones\nand adjust per-app volume",
     "sound", L"ms-settings:apps-volume",
     L"Change your default speakers or headphones in 1 click and control individual app volumes.",
     RGB(16, 138, 86), RGB(255, 255, 255), RGB(222, 228, 236)},

    {L"SCREEN", L"Display & Night Light", L"Change screen resolution, text\nscale & warm eye-care filter",
     "display", L"ms-settings:display",
     L"Adjust monitor resolution, text scaling, or slide Night Light warmth for comfortable evening viewing.",
     RGB(217, 119, 6), RGB(255, 255, 255), RGB(222, 228, 236)},

    {L"UPDATE", L"Windows Updates", L"Check & install Windows updates\non your own schedule",
     "update", L"ms-settings:windowsupdate",
     L"Search for pending updates, inspect update history, and install updates when you choose.",
     RGB(0, 120, 212), RGB(255, 255, 255), RGB(222, 228, 236)},

    {L"FIXES", L"Win11 Fixes, I/O & Tweaks", L"Fix ucpd.sys, SMB, Open File warning,\nDisk/Network I/O, menu & shells",
     "fixes", L"ms-settings:personalization",
     L"Disable & reverse Win11 annoyances (ucpd.sys, 24H2 network sharing, Open File warning, ads), Disk/NTFS/Network I/O tweaks, classic menu & shells.",
     RGB(124, 58, 207), RGB(255, 255, 255), RGB(222, 228, 236)},

    {L"CLEAN", L"Clean Windows Bloat", L"Safely turn off unwanted UWP\napps with 1-click undo",
     "uwp", L"ms-settings:appsfeatures",
     L"Safely disable unwanted Windows bloat (Widgets, Copilot, Bing, Tips) with guaranteed 1-click Restore All.",
     RGB(196, 43, 28), RGB(255, 255, 255), RGB(222, 228, 236)},
};

struct SimpleActionPill {
    const wchar_t* label;
    const wchar_t* tooltip;
    int ctrl_id;
    COLORREF fill;
    COLORREF text_col;
};

// ============================================================================
// Main Hub Control Center IDs & Advanced 30-Tile Launchpad
// ============================================================================

enum HubCtrlId {
    ID_TAB = 100,
    ID_STATUS = 101,

    // Top Header buttons
    ID_HDR_MODE_TOGGLE   = 109,
    ID_HDR_QUICK_ENABLE  = 110,
    ID_HDR_START_TRAY    = 111,
    ID_HDR_SHELLS        = 112,
    ID_HDR_UWP_MGR       = 113,
    ID_HDR_BEGINNER_HELP = 114,

    // Simple Mode colorful cards (150..165) & bottom pills (170..179)
    ID_SIMPLE_CARD_BASE  = 150,
    ID_SIMPLE_ENABLE     = 170,
    ID_SIMPLE_TO_ADV     = 173,

    // Tab 0 (Advanced): Launchpad buttons (200..240)
    ID_BTN_BASE = 200,

    // Tab 1 (Advanced): Routes Explorer
    ID_ROUTE_FILTER = 300,
    ID_ROUTE_LIST = 301,
    ID_ROUTE_LAUNCH = 302,
    ID_ROUTE_OVERRIDE = 303,

    // Tab 2 (Advanced): Registry, Theme & Portable Profiles
    ID_CHK_SETTINGS = 400,
    ID_CHK_FLYOUTS = 401,
    ID_CHK_INBOX = 402,
    ID_CHK_EDGE = 403,
    ID_CHK_BLOAT = 404,
    ID_CHK_LOG = 405,
    ID_CB_THEME = 406,
    ID_BTN_INSTALL = 410,
    ID_BTN_UNINSTALL = 411,
    ID_BTN_EXPORT = 412,
    ID_BTN_REFRESH_REG = 413,
    ID_REG_LIST = 414,
    ID_BTN_PROF_EXPORT = 415,
    ID_BTN_PROF_IMPORT = 416,
    ID_BTN_SNAPSHOTS   = 417,
};

static const SimpleActionPill kSimplePills[] = {
    {L"Enable Win32Bridge (1-Click Safe Setup)",
     L"Saves a backup snapshot first, activates classic Win32 links for your user account, and starts the taskbar tray icon.",
     ID_SIMPLE_ENABLE, RGB(16, 138, 86), RGB(255, 255, 255)},
    {L"More Tools & Advanced Settings (30 Tools) >>",
     L"Switch to Advanced Mode for WinUI 3 Flyouts, Performance/DNS/Power, Rescue & Snapshots, Disk Space, Context Menu, Local Accounts & 175+ URI routes.",
     ID_SIMPLE_TO_ADV, RGB(0, 103, 192), RGB(255, 255, 255)},
};

struct LaunchTile {
    const wchar_t* label;
    const char* applet_id;
    const wchar_t* uri_hint;
    const wchar_t* tooltip;
    int group_idx; // 0 = Settings & Shells (5x2), 1 = Quick Popups & Perf (5x2), 2 = Classic Apps & Power Tools (5x2)
};

static const LaunchTile kLaunchTiles[] = {
    // Group 0: Settings, Tweaks & Multi-Shell (5x2 = 10 tiles)
    {L"Wi-Fi && Network",         "wifi",            L"ms-settings:network-wifi",
     L"Scan Wi-Fi networks, fix Win11 24H2 Location blocking, connect using WPA2/WPA3, view IPv4 adapters, or open ncpa.cpl.\nReplaces: ms-settings:network-wifi", 0},
    {L"Sound && VU Mixer",        "sound",           L"ms-settings:apps-volume",
     L"Switch playback devices with 1 click, monitor live WASAPI output VU levels, and control per-app volumes.\nReplaces: ms-settings:sound & apps-volume", 0},
    {L"Display && HDR/DPI",       "display",         L"ms-settings:display",
     L"Change monitor resolution/Hz, toggle HDR, adjust per-monitor DPI scaling, and slide Night Light warmth.\nReplaces: ms-settings:display & nightlight", 0},
    {L"Windows Update",           "update",          L"ms-settings:windowsupdate",
     L"Manual WUA updates, version pinning (TargetReleaseVersion), pause updates 35/365d & block forced auto-reboots.\nReplaces: ms-settings:windowsupdate", 0},
    {L"Privacy Controls",         "privacy",         L"ms-settings:privacy",
     L"Turn Camera, Microphone, Location, Contacts, and Advertising ID permissions on or off with clear checkboxes.\nReplaces: ms-settings:privacy-*", 0},
    {L"Bluetooth && Devices",     "bluetooth",       L"ms-settings:bluetooth",
     L"View paired Bluetooth devices and MAC addresses, remove old pairings, or jump straight to classic bthprops.cpl.\nReplaces: ms-settings:bluetooth", 0},
    {L"Apps && Autoruns",         "apps",            L"ms-settings:appsfeatures",
     L"Search installed desktop programs to uninstall quickly, plus Autoruns-Lite for Run/Startup/Services with safe reversible disable.\nReplaces: ms-settings:appsfeatures & startupapps", 0},
    {L"Default Apps",             "defaultapps",     L"ms-settings:defaultapps",
     L"Inspect file & protocol handlers (.pdf, .png, .mp4, http, mailto) and assign any Win32 .exe directly.\nReplaces: ms-settings:defaultapps", 0},
    {L"Tweaks, Fixes && I/O",     "tweaks",          L"ms-settings:personalization",
     L"Classic Win11 Explorer Tweaks, Win11 Annoyance Fixes (ucpd.sys, 24H2 SMB, Open File warning), and Reversible Disk/NTFS/Network I/O Tweaks.", 0},
    {L"Multi-Shell Bridge",       "shells",          L"ms-settings:personalization-start",
     L"Partner with ANY shell: Open-Shell, ExplorerPatcher, StartAllBack, Start11, RetroBar, Windhawk, Cairo, Blackbox, LiteStep, or Custom .exe!", 0},

    // Group 1: Quick Popups, Performance, Power & Rescue (5x2 = 10 tiles)
    {L"Available Networks",       "flyout-net",      L"ms-availablenetworks:",
     L"Compact popup above the taskbar clock for quick Wi-Fi connecting/disconnecting.\nHotkey: Ctrl+Alt+N", 1},
    {L"Quick Controls && Log",    "flyout-controls", L"ms-actioncenter:",
     L"Volume, Brightness, Night Light, Sleep, and Classic Notification History log.\nHotkey: Ctrl+Alt+A", 1},
    {L"Display Projection",       "flyout-project",  L"ms-projection:",
     L"Switch between PC screen only, Duplicate, Extend, or Second screen only (keys 1-4).\nHotkey: Ctrl+Alt+P", 1},
    {L"ScreenClip && Annotate",   "flyout-clip",     L"ms-screenclip:",
     L"Drag any region to copy + open native GDI Annotator (Pen, Highlight, Arrow, Box, Redact, Undo, PNG/BMP).\nHotkey: Ctrl+Alt+S", 1},
    {L"Perf, DNS && GPU",         "perf",            L"ms-settings:network",
     L"1-click DNS Quick-Switcher (Cloudflare/Quad9/Google/AdGuard), Nagle TCP tweaks, MPO/GameDVR/Mouse/HAGS latency tweaks.", 1},
    {L"Clipboard History",        "clipboard",       L"ms-settings:clipboard",
     L"Searchable multi-item clipboard history with Pin/Unpin and instant paste into your previous window.\nHotkey: Ctrl+Alt+V", 1},
    {L"Virtual Desktops",         "desktops",        L"ms-taskswitcher:",
     L"Instant Win32 window & Virtual Desktop switcher replacing the UWP Task View overlay.\nHotkey: Ctrl+Alt+T", 1},
    {L"Emoji && Symbols",         "flyout-emoji",    L"ms-inputapp:",
     L"Search and insert emojis, arrows, math symbols, and currency signs into any app.\nHotkey: Ctrl+Alt+E", 1},
    {L"Power && SMART",           "power",           L"ms-settings:powersleep",
     L"Power Plan switcher, Ultimate Performance unlocker, USB Selective Suspend, Hibernate toggle & SMART Drive Health inspector.", 1},
    {L"Rescue && Snapshots",      "rescue",          L"ms-settings:troubleshoot",
     L"1-click Icon/Thumb Cache rebuild, Print Spooler reset, Temp/Shader cleaner, SFC/DISM, Restore Point & .w32b Snapshot Rollback History.", 1},

    // Group 2: Classic Built-in Apps & Power Tools (5x2 = 10 tiles)
    {L"Windows Defender",         "defender",        L"ms-windows-defender:",
     L"View Defender real-time status & signatures via WMI, and run Quick Scans, Full Scans, or updates.\nReplaces: ms-windows-defender:", 2},
    {L"Clock && Timer",           "clock",           L"ms-clock:",
     L"Stopwatch with laps, Countdown Timer with alert sound, and Local/UTC/World Clock.\nReplaces: ms-clock:", 2},
    {L"Package Store (winget)",   "store",           L"ms-windows-store:",
     L"Search, install, list, and upgrade Windows software via winget without Microsoft Store.\nReplaces: ms-windows-store:", 2},
    {L"Native Photo Viewer",      "photos",          L"ms-photos:",
     L"Instant image viewer for PNG, JPG, BMP, GIF, TIFF, WebP with zoom, fit, and 90-degree rotate.\nReplaces: ms-photos:", 2},
    {L"Disk Space Analyzer",      "diskspace",       L"ms-settings:storagesense",
     L"Mini WinDirStat pure-GDI folder & file size analyzer with proportional usage bar and Recycle Bin cleanup.\nReplaces: ms-settings:storagesense", 2},
    {L"Safe MFT Search",          "search",          L"search-ms:",
     L"Fast local file & NTFS MFT search that strictly blocks dangerous remote SMB/UNC search-ms: links.\nReplaces: search-ms:", 2},
    {L"Sound Recorder (WAV)",     "recorder",        L"ms-soundrecorder:",
     L"Pure Win32 44.1 kHz 16-bit PCM WAV microphone recorder with live VU bar & playback.\nReplaces: ms-soundrecorder:", 2},
    {L"Webcam Snapshot",          "camera",          L"ms-camera:",
     L"Pure Win32 avicap32 webcam live preview and instant BMP photo capture (XP SP3 to Win11).\nReplaces: ms-camera:", 2},
    {L"Context && Accounts",      "contextmenu",     L"ms-settings:accounts",
     L"Right-Click Context Menu Manager (CMD Here, Copy Path, SHA-256, Take Ownership, Shell Extensions) & Local User Accounts (works on Home!).", 2},
    {L"Classic Control Panel",    "__cpl__",         L"control.exe",
     L"Opens the classic Windows Control Panel directly (control.exe).", 2},
};

struct HubState {
    HINSTANCE hInst = nullptr;
    int force_mode = -1; // -1 = config, 1 = simple, 0 = advanced
    bool simple_mode = true;

    HWND tip = nullptr;
    HWND tab = nullptr;
    HWND status = nullptr;
    HWND btn_mode_toggle = nullptr;
    HWND btn_qhelp = nullptr;
    HWND lbl_hdr_title = nullptr;
    HWND lbl_hdr_sub = nullptr;

    HICON app_icon_big = nullptr;
    HFONT title_font = nullptr;
    HFONT card_title_font = nullptr;
    HFONT card_sub_font = nullptr;
    HFONT badge_font = nullptr;
    HBRUSH header_brush = nullptr;

    std::vector<HWND> adv_hdr_ctrls;
    std::vector<HWND> simple_ctrls;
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
    HWND cb_theme = nullptr;

    UserConfig cfg;

    ~HubState() {
        if (title_font) DeleteObject(title_font);
        if (card_title_font) DeleteObject(card_title_font);
        if (card_sub_font) DeleteObject(card_sub_font);
        if (badge_font) DeleteObject(badge_font);
        if (header_brush) DeleteObject(header_brush);
    }
};

void update_view_visibility(HubState* st, HWND hwnd) {
    auto toggle = [](const std::vector<HWND>& v, bool show) {
        for (HWND h : v) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    };

    if (st->simple_mode) {
        ShowWindow(st->tab, SW_HIDE);
        toggle(st->tab0_ctrls, false);
        toggle(st->tab1_ctrls, false);
        toggle(st->tab2_ctrls, false);
        toggle(st->adv_hdr_ctrls, false);
        toggle(st->simple_ctrls, true);
        if (st->lbl_hdr_title) SetWindowTextW(st->lbl_hdr_title, L"Win32Bridge v3.1");
        if (st->lbl_hdr_sub)   SetWindowTextW(st->lbl_hdr_sub, L"Modern Fluent Win32 controls — 100% pure C++ & reversible.");
        if (st->btn_qhelp)       SetWindowPos(st->btn_qhelp, nullptr, 744, 19, 76, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_mode_toggle) {
            SetWindowPos(st->btn_mode_toggle, nullptr, 828, 19, 138, 32, SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowTextW(st->btn_mode_toggle, L"Advanced Mode >>");
        }
        SendMessageW(st->status, SB_SETTEXTW, 0,
                     reinterpret_cast<LPARAM>(L"Simple Mode (Beginner Friendly) — Hover any card for tips, or click 'Advanced Mode >>' for all 30 tools."));
    } else {
        toggle(st->simple_ctrls, false);
        toggle(st->adv_hdr_ctrls, true);
        ShowWindow(st->tab, SW_SHOW);
        int idx = TabCtrl_GetCurSel(st->tab);
        if (idx < 0) idx = 0;
        toggle(st->tab0_ctrls, idx == 0);
        toggle(st->tab1_ctrls, idx == 1);
        toggle(st->tab2_ctrls, idx == 2);
        if (st->lbl_hdr_title) SetWindowTextW(st->lbl_hdr_title, L"Win32Bridge v3.1 — Control Center");
        if (st->lbl_hdr_sub)   SetWindowTextW(st->lbl_hdr_sub, L"All 30 Win32 tools, WinUI 3 Fluent flyouts, 175+ ms-* routes & .w32b profiles.");
        if (st->btn_mode_toggle) {
            SetWindowPos(st->btn_mode_toggle, nullptr, 496, 19, 108, 32, SWP_NOZORDER | SWP_NOACTIVATE);
            SetWindowTextW(st->btn_mode_toggle, L"Simple Mode");
        }
        if (st->btn_qhelp) SetWindowPos(st->btn_qhelp, nullptr, 908, 19, 58, 32, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

std::string route_override_key(const RouteEntry& r) {
    if (std::string(r.target) == "*") return r.scheme;
    return std::string(r.scheme) + ":" + r.target;
}

void populate_routes(HubState* st, const std::string& filter_lower) {
    ListView_DeleteAllItems(st->route_list);
    const auto& routes = builtin_routes();
    int shown = 0;
    for (size_t i = 0; i < routes.size(); ++i) {
        const auto& r = routes[i];
        std::string full_uri = std::string(r.scheme) + ":" + r.target;
        std::string ov_key = route_override_key(r);
        auto it = st->cfg.overrides.find(ov_key);
        bool has_ov = (it != st->cfg.overrides.end());
        std::string shown_kind = has_ov ? "Custom Override" : route_kind_name(r.kind);
        std::string shown_act  = has_ov ? it->second : r.action;

        if (!filter_lower.empty()) {
            std::string hay = to_lower_ascii(full_uri + " " + shown_act + " " + r.category + " " + r.description);
            if (hay.find(filter_lower) == std::string::npos) continue;
        }
        lv_add_row(st->route_list, {
            utf8_to_wide(full_uri),
            utf8_to_wide(r.category),
            utf8_to_wide(shown_kind),
            utf8_to_wide(shown_act),
            utf8_to_wide(r.description)
        }, static_cast<LPARAM>(i));
        ++shown;
    }
    if (!st->simple_mode) {
        std::wstring msg = L"Showing " + std::to_wstring(shown) + L" of " +
                           std::to_wstring(routes.size()) + L" ms-* routes (" +
                           std::to_wstring(st->cfg.overrides.size()) + L" custom override(s)).";
        SendMessageW(st->status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
    }
}

void populate_registry_status(HubState* st) {
    ListView_DeleteAllItems(st->reg_list);
    std::wstring dispatch_exe = find_sibling_exe(L"msdispatch.exe");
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
    if (!st->simple_mode) {
        std::wstring msg = std::to_wstring(active) + L" / " + std::to_wstring(items.size()) +
                           L" ms-* schemes routed via Win32Bridge. Hover any button for beginner tips.";
        SendMessageW(st->status, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
    }
}

void sync_config_from_checks(HubState* st) {
    st->cfg.redirect_settings    = (SendMessageW(st->chk_settings, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_flyouts     = (SendMessageW(st->chk_flyouts,  BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_inbox_apps  = (SendMessageW(st->chk_inbox,    BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.redirect_edge        = (SendMessageW(st->chk_edge,     BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.block_bloat_and_risk = (SendMessageW(st->chk_bloat,    BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.log_blocked_uris     = (SendMessageW(st->chk_log,      BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cfg.simple_mode          = st->simple_mode;
    int tsel = static_cast<int>(SendMessageW(st->cb_theme, CB_GETCURSEL, 0, 0));
    static const char* kThemes[] = {"auto", "light", "dark", "classic"};
    if (tsel >= 0 && tsel < 4) st->cfg.theme_mode = kThemes[tsel];
    save_config_file(get_config_path_utf8(), st->cfg);
}

void sync_checks_from_config(HubState* st) {
    SendMessageW(st->chk_settings, BM_SETCHECK, st->cfg.redirect_settings    ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_flyouts,  BM_SETCHECK, st->cfg.redirect_flyouts     ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_inbox,    BM_SETCHECK, st->cfg.redirect_inbox_apps  ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_edge,     BM_SETCHECK, st->cfg.redirect_edge        ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_bloat,    BM_SETCHECK, st->cfg.block_bloat_and_risk ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_log,      BM_SETCHECK, st->cfg.log_blocked_uris     ? BST_CHECKED : BST_UNCHECKED, 0);
    int tidx = 0;
    if (st->cfg.theme_mode == "light") tidx = 1;
    else if (st->cfg.theme_mode == "dark") tidx = 2;
    else if (st->cfg.theme_mode == "classic") tidx = 3;
    SendMessageW(st->cb_theme, CB_SETCURSEL, tidx, 0);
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

void edit_selected_route_override(HubState* st, HWND hwnd) {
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
    std::string key = route_override_key(r);
    std::string cur = st->cfg.overrides.count(key) ? st->cfg.overrides[key] : r.action;

    std::wstring new_act;
    bool reset_def = false;
    if (prompt_route_override_dialog(st->hInst, hwnd, utf8_to_wide(key), utf8_to_wide(cur), new_act, reset_def)) {
        if (reset_def || new_act.empty()) {
            st->cfg.overrides.erase(key);
        } else {
            st->cfg.overrides[key] = wide_to_utf8(new_act);
        }
        save_config_file(get_config_path_utf8(), st->cfg);
        wchar_t fbuf[256] = {};
        GetWindowTextW(st->route_filter, fbuf, 255);
        populate_routes(st, to_lower_ascii(wide_to_utf8(fbuf)));
    }
}

void show_beginner_guide(HWND hwnd) {
    MessageBoxW(hwnd,
        L"Welcome to Win32Bridge v3.1.0!\n\n"
        L"SIMPLE MODE vs ADVANCED MODE:\n"
        L"- Simple Mode shows only the 6 everyday essentials — clean, safe, and clutter-free.\n"
        L"- All 7 taskbar flyouts (Quick Settings, Wi-Fi, Projection, Clipboard, Emoji, Desktops & ScreenClip) feature a pure-C++ WinUI 3 Fluent UI with zero UWP/XAML overhead.\n"
        L"- Click 'Advanced Mode >>' anytime to unlock all 30 classic tools, 175+ ms-* routes, custom overrides, Theme Engine, and portable .w32b profiles.\n\n"
        L"WI-FI TIP ON WINDOWS 11 24H2+:\n"
        L"If Wi-Fi networks don't appear, open 'Wi-Fi & Internet' and click 'Fix Win11 Wi-Fi Scan'.\n\n"
        L"100% REVERSIBLE: Restore Windows defaults anytime from Advanced Mode -> Tab 3.",
        L"Win32Bridge v3.1.0 — Beginner Guide", MB_OK | MB_ICONINFORMATION);
}

void draw_simple_card(const DRAWITEMSTRUCT* dis, HubState* st, const SimpleCard& card) {
    HDC dc = dis->hDC;
    RECT r = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;

    // Clear outer corners to Mica-light canvas
    FillRect(dc, &r, get_canvas_brush());

    RECT cr = r;
    InflateRect(&cr, -2, -2);
    if (pressed) OffsetRect(&cr, 0, 1);

    // Subtle WinUI 3 elevation card shadow
    RECT sh = cr;
    OffsetRect(&sh, 0, 2);
    HBRUSH sh_br = CreateSolidBrush(RGB(220, 227, 238));
    HPEN sh_pen = CreatePen(PS_SOLID, 1, RGB(220, 227, 238));
    HGDIOBJ old_br = SelectObject(dc, sh_br);
    HGDIOBJ old_pen = SelectObject(dc, sh_pen);
    RoundRect(dc, sh.left, sh.top, sh.right, sh.bottom, 14, 14);
    SelectObject(dc, old_br);
    SelectObject(dc, old_pen);
    DeleteObject(sh_br);
    DeleteObject(sh_pen);

    // Pure-white elevated WinUI 3 rounded card + crisp hairline border
    COLORREF bg = pressed ? RGB(242, 246, 252) : card.bg;
    HBRUSH fill_br = CreateSolidBrush(bg);
    HPEN border_pen = CreatePen(PS_SOLID, focused ? 2 : 1, focused ? card.accent : card.border);
    old_br = SelectObject(dc, fill_br);
    old_pen = SelectObject(dc, border_pen);
    RoundRect(dc, cr.left, cr.top, cr.right, cr.bottom, 14, 14);
    SelectObject(dc, old_br);
    SelectObject(dc, old_pen);
    DeleteObject(fill_br);
    DeleteObject(border_pen);

    // Sleek WinUI 3 bottom elevation hairline
    if (!pressed) {
        HPEN bp = CreatePen(PS_SOLID, 1, RGB(196, 206, 220));
        HGDIOBJ obp = SelectObject(dc, bp);
        MoveToEx(dc, cr.left + 8, cr.bottom - 1, nullptr);
        LineTo(dc, cr.right - 8, cr.bottom - 1);
        SelectObject(dc, obp);
        DeleteObject(bp);
    }

    // Sleek rounded top accent pill stripe
    HBRUSH acc_br = CreateSolidBrush(card.accent);
    HPEN acc_pen = CreatePen(PS_SOLID, 1, card.accent);
    old_br = SelectObject(dc, acc_br);
    old_pen = SelectObject(dc, acc_pen);
    RoundRect(dc, cr.left + 14, cr.top + 1, cr.right - 14, cr.top + 5, 4, 4);

    // Sleek category badge pill
    RECT badge_r = {cr.left + 16, cr.top + 18, cr.left + 84, cr.top + 40};
    RoundRect(dc, badge_r.left, badge_r.top, badge_r.right, badge_r.bottom, 8, 8);
    SelectObject(dc, old_br);
    SelectObject(dc, old_pen);
    DeleteObject(acc_pen);
    DeleteObject(acc_br);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    HGDIOBJ old_f = SelectObject(dc, st->badge_font);
    DrawTextW(dc, card.badge, -1, &badge_r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Bold executive title
    RECT tr = {cr.left + 16, cr.top + 52, cr.right - 12, cr.top + 80};
    SetTextColor(dc, kColTextPrimary);
    SelectObject(dc, st->card_title_font);
    DrawTextW(dc, card.title, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

    // Crisp muted 2-line description
    RECT sr = {cr.left + 16, cr.top + 82, cr.right - 12, cr.bottom - 12};
    SetTextColor(dc, kColTextMuted);
    SelectObject(dc, st->card_sub_font);
    DrawTextW(dc, card.subtitle, -1, &sr, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX);

    SelectObject(dc, old_f);
}

void draw_simple_pill(const DRAWITEMSTRUCT* dis, HubState*, const SimpleActionPill& pill) {
    HDC dc = dis->hDC;
    RECT r = dis->rcItem;
    FillRect(dc, &r, get_canvas_brush());
    RECT cr = r;
    InflateRect(&cr, -1, -1);
    DRAWITEMSTRUCT adj = *dis;
    adj.rcItem = cr;
    draw_pro_button(&adj, pill.fill, pill.fill, pill.text_col, 10, get_ui_bold_font());
}

LRESULT CALLBACK hub_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<HubState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<HubState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            load_config_file(get_config_path_utf8(), st->cfg);
            st->simple_mode = (st->force_mode >= 0) ? (st->force_mode == 1) : st->cfg.simple_mode;

            apply_app_icon(st->hInst, hwnd);
            st->app_icon_big = get_app_icon(st->hInst, false);
            st->tip = create_tooltip(st->hInst, hwnd);
            st->header_brush = CreateSolidBrush(kColNavy);

            st->title_font = CreateFontW(-19, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            st->card_title_font = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            st->card_sub_font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            st->badge_font = CreateFontW(-11, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            // --- Modern Fluent Header Banner with Embedded Icon & Slate/Cobalt Pill Buttons ---
            HWND lbl_title = CreateWindowExW(0, L"STATIC", L"Win32Bridge v3.1",
                WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_NOPREFIX, 72, 12, 418, 26, hwnd, nullptr, st->hInst, nullptr);
            HWND lbl_sub = CreateWindowExW(0, L"STATIC",
                L"Modern Fluent Win32 controls — 100% pure C++ & reversible.",
                WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_NOPREFIX, 72, 40, 418, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lbl_hdr_title = lbl_title;
            st->lbl_hdr_sub   = lbl_sub;

            st->btn_mode_toggle = CreateWindowExW(0, L"BUTTON", L"Advanced Mode >>",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 828, 19, 138, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_MODE_TOGGLE), st->hInst, nullptr);
            HWND btn_qenable = CreateWindowExW(0, L"BUTTON", L"Quick Enable",
                WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, 610, 19, 92, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_QUICK_ENABLE), st->hInst, nullptr);
            HWND btn_qtray = CreateWindowExW(0, L"BUTTON", L"Start Tray",
                WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, 708, 19, 76, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_START_TRAY), st->hInst, nullptr);
            HWND btn_qshells = CreateWindowExW(0, L"BUTTON", L"Shells",
                WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, 790, 19, 58, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_SHELLS), st->hInst, nullptr);
            HWND btn_quwp = CreateWindowExW(0, L"BUTTON", L"UWP",
                WS_CHILD | BS_OWNERDRAW | WS_TABSTOP, 854, 19, 48, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_UWP_MGR), st->hInst, nullptr);
            st->btn_qhelp = CreateWindowExW(0, L"BUTTON", L"Guide?",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP, 744, 19, 76, 32,
                hwnd, reinterpret_cast<HMENU>(ID_HDR_BEGINNER_HELP), st->hInst, nullptr);
            st->adv_hdr_ctrls = {btn_qenable, btn_qtray, btn_qshells, btn_quwp};

            add_tooltip(st->tip, hwnd, st->btn_mode_toggle,
                L"Switch anytime between Simple Mode (6 everyday tools) and Advanced Mode (all 30 tools, 175+ routes, overrides & profiles).");
            add_tooltip(st->tip, hwnd, btn_qenable,
                L"One-click setup: registers Win32Bridge for ms-settings:, taskbar flyouts, and inbox apps (current user only).");
            add_tooltip(st->tip, hwnd, btn_qtray,
                L"Starts the taskbar tray icon, Clipboard History listener, and global hotkeys.");
            add_tooltip(st->tip, hwnd, btn_qshells,
                L"Multi-Shell Companion Bridge supporting Open-Shell, ExplorerPatcher, StartAllBack, Start11, RetroBar, Windhawk, Cairo, Blackbox, LiteStep, or Custom .exe.");
            add_tooltip(st->tip, hwnd, btn_quwp,
                L"Rename (.w32b_disabled), Disable, Remove, or 1-click Restore all 42 Windows UWP components.");
            add_tooltip(st->tip, hwnd, st->btn_qhelp,
                L"Plain-English Beginner Guide, Wi-Fi Win11 tip, and global hotkey cheat sheet.");

            // ================================================================
            // SIMPLE MODE VIEW (6 Spacious Everyday Cards + 2 Primary Actions)
            // ================================================================
            HWND s_intro = CreateWindowExW(0, L"STATIC",
                L"What would you like to manage?",
                WS_CHILD | SS_NOPREFIX, 20, 86, 940, 22, hwnd, nullptr, st->hInst, nullptr);
            st->simple_ctrls.push_back(s_intro);

            const int sc_count = static_cast<int>(sizeof(kSimpleCards) / sizeof(kSimpleCards[0]));
            for (int i = 0; i < sc_count; ++i) {
                int r = i / 3;
                int c = i % 3;
                int x = 20 + c * 322;
                int y = 118 + r * 184;
                HWND card_btn = CreateWindowExW(0, L"BUTTON", kSimpleCards[i].title,
                    WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
                    x, y, 304, 166,
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_SIMPLE_CARD_BASE + i)),
                    st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, card_btn, kSimpleCards[i].tooltip);
                st->simple_ctrls.push_back(card_btn);
            }

            HWND s_qhdr = CreateWindowExW(0, L"STATIC",
                L"Quick Setup:",
                WS_CHILD | SS_NOPREFIX, 20, 488, 440, 22, hwnd, nullptr, st->hInst, nullptr);
            st->simple_ctrls.push_back(s_qhdr);

            const int pill_count = static_cast<int>(sizeof(kSimplePills) / sizeof(kSimplePills[0]));
            for (int i = 0; i < pill_count; ++i) {
                int x = 20 + i * 484;
                HWND pbtn = CreateWindowExW(0, L"BUTTON", kSimplePills[i].label,
                    WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
                    x, 516, 464, 46,
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kSimplePills[i].ctrl_id)),
                    st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, pbtn, kSimplePills[i].tooltip);
                st->simple_ctrls.push_back(pbtn);
            }

            HWND s_tipbox = CreateWindowExW(0, L"STATIC",
                L"Everything is 100% safe & reversible with automatic rollback snapshots. Switch to Advanced Mode anytime for all 30 tools.",
                WS_CHILD | SS_NOPREFIX, 20, 578, 944, 24, hwnd, nullptr, st->hInst, nullptr);
            st->simple_ctrls.push_back(s_tipbox);

            // ================================================================
            // ADVANCED MODE VIEW (3 Tabs: 30 Flat-Modern Tiles, 175+ Routes, Setup)
            // ================================================================
            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_CLIPSIBLINGS,
                12, 78, 952, 544, hwnd, reinterpret_cast<HMENU>(ID_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. Launchpad (30 Classic Tools)");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. All ms-* Routes && Custom Overrides");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"3. Setup, Theme, Snapshots && .w32b Profiles");
            TabCtrl_InsertItem(st->tab, 2, &ti);

            st->status = CreateWindowExW(0, STATUSCLASSNAMEW,
                L"Win32Bridge v3.1.0 — Ready.",
                WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(ID_STATUS), st->hInst, nullptr);

            // --- Tab 0: 30-Tile Flat-Modern Launchpad ---
            HWND grp0 = CreateWindowExW(0, L"BUTTON", L"System, Settings, Tweaks && Multi-Shell  (Replaces Windows Settings app)",
                WS_CHILD | BS_GROUPBOX, 26, 112, 924, 152, hwnd, nullptr, st->hInst, nullptr);
            HWND grp1 = CreateWindowExW(0, L"BUTTON", L"Quick Popups, Performance, Power && Rescue  (Flyouts, DNS/GPU, SMART && Snapshots)",
                WS_CHILD | BS_GROUPBOX, 26, 272, 924, 152, hwnd, nullptr, st->hInst, nullptr);
            HWND grp2 = CreateWindowExW(0, L"BUTTON", L"Classic Built-in Apps && Power Tools  (Disk Space, Context Menu, Local Accounts && Inbox Apps)",
                WS_CHILD | BS_GROUPBOX, 26, 432, 924, 152, hwnd, nullptr, st->hInst, nullptr);
            st->tab0_ctrls.push_back(grp0);
            st->tab0_ctrls.push_back(grp1);
            st->tab0_ctrls.push_back(grp2);

            int g_counts[3] = {0, 0, 0};
            const int g_top[3]  = {136, 296, 456};
            const int g_cols[3] = {5, 5, 5};
            const int g_bw[3]   = {170, 170, 170};
            const int g_bh[3]   = {52, 52, 52};
            const int g_gapx[3] = {10, 10, 10};
            const int g_gapy[3] = {10, 10, 10};

            const int count = static_cast<int>(sizeof(kLaunchTiles) / sizeof(kLaunchTiles[0]));
            for (int i = 0; i < count; ++i) {
                int g = kLaunchTiles[i].group_idx;
                int idx_in_g = g_counts[g]++;
                int r = idx_in_g / g_cols[g];
                int c = idx_in_g % g_cols[g];
                int x = 42 + c * (g_bw[g] + g_gapx[g]);
                int y = g_top[g] + r * (g_bh[g] + g_gapy[g]);

                HWND btn = CreateWindowExW(0, L"BUTTON", kLaunchTiles[i].label,
                    WS_CHILD | BS_OWNERDRAW | WS_TABSTOP,
                    x, y, g_bw[g], g_bh[g],
                    hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_BASE + i)), st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, btn, kLaunchTiles[i].tooltip);
                st->tab0_ctrls.push_back(btn);
            }

            // --- Tab 1: Routes Table + Custom Override Editor ---
            HWND flbl = CreateWindowExW(0, L"STATIC", L"Search ms-* URI or keyword:",
                WS_CHILD, 28, 118, 175, 22, hwnd, nullptr, st->hInst, nullptr);
            st->route_filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | ES_AUTOHSCROLL, 206, 115, 434, 24,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_FILTER), st->hInst, nullptr);
            HWND btn_ov = CreateWindowExW(0, L"BUTTON", L"Edit Override...",
                WS_CHILD | BS_PUSHBUTTON, 648, 114, 140, 26,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_OVERRIDE), st->hInst, nullptr);
            HWND btn_launch = CreateWindowExW(0, L"BUTTON", L"Test Launch URI",
                WS_CHILD | BS_PUSHBUTTON, 796, 114, 150, 26,
                hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LAUNCH), st->hInst, nullptr);

            st->route_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 148, 918, 460, hwnd, reinterpret_cast<HMENU>(ID_ROUTE_LIST), st->hInst, nullptr);
            style_modern_listview(st->route_list, st->cfg.theme_mode == "classic");
            lv_add_column(st->route_list, 0, L"URI Route", 250);
            lv_add_column(st->route_list, 1, L"Category", 115);
            lv_add_column(st->route_list, 2, L"Handler Type", 120);
            lv_add_column(st->route_list, 3, L"Win32 Target / Override", 205);
            lv_add_column(st->route_list, 4, L"Description", 206);

            add_tooltip(st->tip, hwnd, st->route_filter,
                L"Type keywords like 'wifi', 'clipboard', 'camera', 'edge', or 'msdt' to filter all 175+ Windows URI routes.");
            add_tooltip(st->tip, hwnd, btn_ov,
                L"Assign ANY custom Win32 .exe, built-in applet, or 'block' rule to the selected ms-* route and save it to win32bridge.ini.");
            add_tooltip(st->tip, hwnd, btn_launch,
                L"Runs the highlighted URI through msdispatch.exe so you can test exactly what opens.");
            st->tab1_ctrls = {flbl, st->route_filter, btn_ov, btn_launch, st->route_list};

            // --- Tab 2: Registry Manager, Theme Engine & Portable .w32b Profiles ---
            auto mk_chk = [&](int id, const wchar_t* text, const wchar_t* help, int x, int y, int w, bool checked) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_AUTOCHECKBOX,
                    x, y, w, 22, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                SendMessageW(h, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
                add_tooltip(st->tip, hwnd, h, help);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            st->chk_settings = mk_chk(ID_CHK_SETTINGS, L"Redirect Windows Settings (ms-settings:)",
                L"Routes 120+ ms-settings: links to classic Control Panel applets and Win32Bridge native dialogs.", 28, 116, 330, st->cfg.redirect_settings);
            st->chk_flyouts  = mk_chk(ID_CHK_FLYOUTS,  L"Redirect Shell Flyouts (Network, Controls, ScreenClip, TaskView)",
                L"Routes taskbar flyout URIs to instant Win32 popups.", 375, 116, 460, st->cfg.redirect_flyouts);
            st->chk_inbox    = mk_chk(ID_CHK_INBOX,    L"Redirect Inbox Apps (Defender, Clock, Store, Photos, Recorder, Camera)",
                L"Replaces UWP inbox app URIs with fast native Win32 equivalents and blocks remote search-ms: phishing links.", 28, 142, 455, st->cfg.redirect_inbox_apps);
            st->chk_edge     = mk_chk(ID_CHK_EDGE,     L"Redirect microsoft-edge: links to my real default browser",
                L"Stops Windows Search and widgets from forcing Microsoft Edge.", 495, 142, 430, st->cfg.redirect_edge);
            st->chk_bloat    = mk_chk(ID_CHK_BLOAT,    L"Block Bloat && Risk Schemes (ms-msdt:, Widgets, Copilot)",
                L"Safely neuters the ms-msdt: Follina attack vector plus Tips, Feedback Hub, Widgets, and Copilot nag links.", 28, 168, 455, st->cfg.block_bloat_and_risk);
            st->chk_log      = mk_chk(ID_CHK_LOG,      L"Log blocked URIs to %APPDATA%\\Win32Bridge\\blocked.log",
                L"Optional: records whenever Windows or an app tries to launch a blocked scheme.", 495, 168, 430, st->cfg.log_blocked_uris);

            HWND lbl_th = CreateWindowExW(0, L"STATIC", L"UI Theme:", WS_CHILD, 28, 202, 68, 22, hwnd, nullptr, st->hInst, nullptr);
            st->cb_theme = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | CBS_DROPDOWNLIST, 98, 198, 185, 150,
                hwnd, reinterpret_cast<HMENU>(ID_CB_THEME), st->hInst, nullptr);
            SendMessageW(st->cb_theme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Auto (Follow Windows)"));
            SendMessageW(st->cb_theme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Light Mode"));
            SendMessageW(st->cb_theme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Dark Mode Titlebar"));
            SendMessageW(st->cb_theme, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Classic Win95/2000 3D"));
            add_tooltip(st->tip, hwnd, st->cb_theme, L"Switch between Auto, Light, Dark DWM Titlebar, or crisp Classic 3D Win32 appearance.");
            st->tab2_ctrls.push_back(lbl_th);
            st->tab2_ctrls.push_back(st->cb_theme);

            auto mk_btn = [&](int id, const wchar_t* text, const wchar_t* help, int x, int y, int w) {
                HWND h = CreateWindowExW(0, L"BUTTON", text, WS_CHILD | BS_PUSHBUTTON,
                    x, y, w, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), st->hInst, nullptr);
                add_tooltip(st->tip, hwnd, h, help);
                st->tab2_ctrls.push_back(h);
                return h;
            };
            mk_btn(ID_BTN_PROF_EXPORT, L"Export .w32b Profile...",
                   L"Saves all routes, overrides, preferred shell, theme, Win11 fixes, I/O, GPU, Update & Context tweaks into one portable .w32b bundle.", 298, 197, 172);
            mk_btn(ID_BTN_PROF_IMPORT, L"Import .w32b Profile...",
                   L"Loads a previously exported .w32b profile on this or another PC (auto-saves a rollback snapshot first!).", 478, 197, 172);
            mk_btn(ID_BTN_SNAPSHOTS,   L"Snapshots && Rollback History...",
                   L"View all automatic & manual .w32b rollback snapshots and restore any previous state in 1 click.", 658, 197, 214);

            mk_btn(ID_BTN_INSTALL,     L"Apply && Install HKCU Handlers",
                   L"Saves a backup snapshot first, then enables the checked protocol groups above for your user account (no Admin needed).", 28, 236, 225);
            mk_btn(ID_BTN_UNINSTALL,   L"Restore Windows Defaults",
                   L"Cleanly removes all Win32Bridge registry overrides so Windows goes back to stock behavior immediately.", 262, 236, 195);
            mk_btn(ID_BTN_EXPORT,      L"Export .reg File...",
                   L"Saves a standard Windows Registry (.reg) script you can review in Notepad or deploy to other PCs.", 466, 236, 150);
            mk_btn(ID_BTN_REFRESH_REG, L"Refresh Status",
                   L"Re-reads the Windows Registry to show which ms-* protocols are currently handled by Win32Bridge.", 625, 236, 125);

            st->reg_list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 274, 918, 334, hwnd, reinterpret_cast<HMENU>(ID_REG_LIST), st->hInst, nullptr);
            style_modern_listview(st->reg_list, st->cfg.theme_mode == "classic");
            lv_add_column(st->reg_list, 0, L"Protocol Scheme", 185);
            lv_add_column(st->reg_list, 1, L"Group", 110);
            lv_add_column(st->reg_list, 2, L"Status", 145);
            lv_add_column(st->reg_list, 3, L"Active Registry Handler", 455);
            st->tab2_ctrls.push_back(st->reg_list);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(lbl_title, WM_SETFONT, reinterpret_cast<WPARAM>(st->title_font), TRUE);
            SendMessageW(s_intro, WM_SETFONT, reinterpret_cast<WPARAM>(get_section_font()), TRUE);
            SendMessageW(s_qhdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_section_font()), TRUE);
            SendMessageW(grp0, WM_SETFONT, reinterpret_cast<WPARAM>(get_section_font()), TRUE);
            SendMessageW(grp1, WM_SETFONT, reinterpret_cast<WPARAM>(get_section_font()), TRUE);
            SendMessageW(grp2, WM_SETFONT, reinterpret_cast<WPARAM>(get_section_font()), TRUE);

            sync_checks_from_config(st);
            apply_window_theme(hwnd, st->cfg.theme_mode);
            populate_routes(st, "");
            populate_registry_status(st);
            update_view_visibility(st, hwnd);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            int id = static_cast<int>(dis->CtlID);

            // Header bar modern Fluent dark-slate & Cobalt Blue pill buttons
            if (id >= ID_HDR_MODE_TOGGLE && id <= ID_HDR_BEGINNER_HELP) {
                FillRect(dis->hDC, &dis->rcItem, st->header_brush);
                COLORREF fill = RGB(36, 54, 86);
                COLORREF bdr  = RGB(68, 96, 140);
                if (id == ID_HDR_QUICK_ENABLE) { fill = RGB(16, 138, 86); bdr = RGB(38, 166, 110); }
                else if (id == ID_HDR_MODE_TOGGLE) { fill = RGB(0, 103, 192); bdr = RGB(96, 205, 255); }
                draw_pro_button(dis, fill, bdr, RGB(255, 255, 255), 8, get_ui_bold_font());
                return TRUE;
            }

            // Simple Mode elevated cards
            const int sc_count = static_cast<int>(sizeof(kSimpleCards) / sizeof(kSimpleCards[0]));
            if (id >= ID_SIMPLE_CARD_BASE && id < ID_SIMPLE_CARD_BASE + sc_count) {
                draw_simple_card(dis, st, kSimpleCards[id - ID_SIMPLE_CARD_BASE]);
                return TRUE;
            }

            // Simple Mode bottom action pills
            const int pill_count = static_cast<int>(sizeof(kSimplePills) / sizeof(kSimplePills[0]));
            for (int i = 0; i < pill_count; ++i) {
                if (id == kSimplePills[i].ctrl_id) {
                    draw_simple_pill(dis, st, kSimplePills[i]);
                    return TRUE;
                }
            }

            // Advanced Mode 30 flat-modern WinUI 3 tiles with rounded left accent pills
            const int adv_count = static_cast<int>(sizeof(kLaunchTiles) / sizeof(kLaunchTiles[0]));
            if (id >= ID_BTN_BASE && id < ID_BTN_BASE + adv_count) {
                const auto& tile = kLaunchTiles[id - ID_BTN_BASE];
                static const COLORREF kGroupAccents[3] = {
                    RGB(0, 103, 192),  // System & Settings (Fluent Cobalt Blue)
                    RGB(13, 148, 136), // WinUI 3 Flyouts & Perf (Teal)
                    RGB(102, 72, 214)  // Classic Built-in Apps (Violet)
                };
                COLORREF acc = kGroupAccents[tile.group_idx % 3];
                draw_pro_button(dis, kColSurface, kColBorder, kColTextPrimary, 8, get_ui_font(), acc);
                return TRUE;
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            RECT cr = {};
            GetClientRect(hwnd, &cr);
            RECT hdr = {0, 0, cr.right, 68};
            FillRect(dc, &hdr, st->header_brush);

            // Fluent Cobalt Blue bottom accent hairline under deep slate-navy header
            RECT accent_line = {0, 68, cr.right, 70};
            HBRUSH gbr = CreateSolidBrush(kColGold);
            FillRect(dc, &accent_line, gbr);
            DeleteObject(gbr);

            // Fluent Mica-light canvas below header
            RECT body = {0, 70, cr.right, cr.bottom};
            FillRect(dc, &body, get_canvas_brush());

            // Draw our embedded Win32Bridge icon cleanly on the left of the header
            if (st && st->app_icon_big) {
                DrawIconEx(dc, 16, 12, st->app_icon_big, 46, 46, 0, nullptr, DI_NORMAL);
            }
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
                SetBkColor(hdc, kColNavy);
                SetTextColor(hdc, pt.y < 30 ? RGB(255, 255, 255) : RGB(192, 218, 248));
                return reinterpret_cast<LRESULT>(st->header_brush);
            }
            if (st && st->simple_mode) {
                SetBkColor(hdc, kColCanvas);
                SetTextColor(hdc, pt.y > 560 ? kColTextMuted : kColTextPrimary);
                return reinterpret_cast<LRESULT>(get_canvas_brush());
            }
            break;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_TAB && nm->code == TCN_SELCHANGE) {
                int sel = TabCtrl_GetCurSel(st->tab);
                update_view_visibility(st, hwnd);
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
            if (id == ID_CB_THEME && code == CBN_SELCHANGE) {
                sync_config_from_checks(st);
                apply_window_theme(hwnd, st->cfg.theme_mode);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (id == ID_HDR_MODE_TOGGLE || id == ID_SIMPLE_TO_ADV) {
                st->simple_mode = (id == ID_SIMPLE_TO_ADV) ? false : !st->simple_mode;
                sync_config_from_checks(st);
                update_view_visibility(st, hwnd);
                return 0;
            }
            if (id == ID_HDR_BEGINNER_HELP) {
                show_beginner_guide(hwnd);
                return 0;
            }
            if (id == ID_HDR_SHELLS) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--applet shells");
                return 0;
            }
            if (id == ID_HDR_UWP_MGR) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp");
                return 0;
            }
            if (id == ID_HDR_START_TRAY) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--tray");
                SendMessageW(st->status, SB_SETTEXTW, 0,
                             reinterpret_cast<LPARAM>(L"Taskbar Tray Companion started (Clipboard History + hotkeys Ctrl+Alt+A/N/V/T/S/P/E/W active)."));
                return 0;
            }
            if (id == ID_HDR_QUICK_ENABLE || id == ID_BTN_INSTALL || id == ID_SIMPLE_ENABLE) {
                sync_config_from_checks(st);
                int count = 0;
                std::wstring msg;
                std::wstring dispatch_exe = find_sibling_exe(L"msdispatch.exe");
                install_protocol_handlers(dispatch_exe, st->cfg, count, msg);
                if (id == ID_SIMPLE_ENABLE) {
                    launch_sibling_exe(L"Win32Bridge.exe", L"--tray");
                    msg += L"\n\nTaskbar Tray Companion has also been started for quick Wi-Fi & Controls access.";
                }
                populate_registry_status(st);
                MessageBoxW(hwnd, msg.c_str(), L"Win32Bridge Quick Setup", MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            if (id == ID_ROUTE_LAUNCH) {
                launch_selected_route(st);
                return 0;
            }
            if (id == ID_ROUTE_OVERRIDE) {
                edit_selected_route_override(st, hwnd);
                return 0;
            }
            const int sc_count = static_cast<int>(sizeof(kSimpleCards) / sizeof(kSimpleCards[0]));
            if (id >= ID_SIMPLE_CARD_BASE && id < ID_SIMPLE_CARD_BASE + sc_count) {
                const auto& card = kSimpleCards[id - ID_SIMPLE_CARD_BASE];
                launch_sibling_exe(L"Win32Bridge.exe",
                                   L"--applet " + utf8_to_wide(card.applet_id) +
                                   L" --uri \"" + card.uri_hint + L"\"");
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
            if (id == ID_BTN_PROF_EXPORT) {
                sync_config_from_checks(st);
                wchar_t file[MAX_PATH] = L"MyDesktop.w32b";
                OPENFILENAMEW ofn = {};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = hwnd;
                ofn.lpstrFilter = L"Win32Bridge Profile (*.w32b)\0*.w32b\0All Files (*.*)\0*.*\0";
                ofn.lpstrFile = file;
                ofn.nMaxFile = MAX_PATH;
                ofn.lpstrDefExt = L"w32b";
                ofn.Flags = OFN_OVERWRITEPROMPT;
                if (GetSaveFileNameW(&ofn)) {
                    PortableProfile prof;
                    prof.config = st->cfg;
                    prof.tweaks = read_shell_tweaks_from_registry();
                    if (save_portable_profile_file(wide_to_utf8(file), prof)) {
                        MessageBoxW(hwnd, L"Exported portable .w32b profile (routes, overrides, shell preference, theme, and Explorer tweaks).",
                                    L"Win32Bridge Profile Export", MB_OK | MB_ICONINFORMATION);
                    }
                }
                return 0;
            }
            if (id == ID_BTN_PROF_IMPORT) {
                wchar_t file[MAX_PATH] = {};
                OPENFILENAMEW ofn = {};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = hwnd;
                ofn.lpstrFilter = L"Win32Bridge Profile (*.w32b)\0*.w32b\0All Files (*.*)\0*.*\0";
                ofn.lpstrFile = file;
                ofn.nMaxFile = MAX_PATH;
                ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                if (GetOpenFileNameW(&ofn)) {
                    PortableProfile prof;
                    if (load_portable_profile_file(wide_to_utf8(file), prof)) {
                        create_auto_safety_snapshot("Before-Profile-Import");
                        st->cfg = prof.config;
                        save_config_file(get_config_path_utf8(), st->cfg);
                        apply_shell_tweaks_to_registry(prof.tweaks);
                        sync_checks_from_config(st);
                        apply_window_theme(hwnd, st->cfg.theme_mode);
                        populate_routes(st, "");
                        MessageBoxW(hwnd, L"Imported .w32b profile and applied all configuration & tweaks!\nAn automatic rollback snapshot was saved first.",
                                    L"Win32Bridge Profile Import", MB_OK | MB_ICONINFORMATION);
                    }
                }
                return 0;
            }
            if (id == ID_BTN_SNAPSHOTS) {
                launch_sibling_exe(L"Win32Bridge.exe", L"--applet snapshots");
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
                    std::wstring dispatch_exe = find_sibling_exe(L"msdispatch.exe");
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

int run_hub_window(HINSTANCE hInst, int force_mode) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = hub_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_HubWindow";
    RegisterClassExW(&wc);

    HubState st;
    st.hInst = hInst;
    st.force_mode = force_mode;

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"Win32Bridge v3.1.0 — Classic Win32 Control Center & Multi-Shell Suite",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 992, 690,
        nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
