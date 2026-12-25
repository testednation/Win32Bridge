#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <shellapi.h>
#include <string>

namespace w32b {

namespace {

constexpr UINT WM_TRAY_ICON          = WM_APP + 101;
constexpr UINT WM_INTERCEPT_ACT      = WM_APP + 102;
constexpr UINT W32B_WM_CLIPUPDATE    = 0x031D; // WM_CLIPBOARDUPDATE (Vista+)

enum TrayAction {
    ACT_CONTROLS  = 1,
    ACT_NETWORK   = 2,
    ACT_CLOCK     = 3,
    ACT_SOUND     = 4,
    ACT_PROJECT   = 5,
    ACT_CLIP      = 6,
    ACT_EMOJI     = 7,
    ACT_UPDATE    = 8,
    ACT_DEFENDER  = 9,
    ACT_HUB       = 10,
    ACT_CLIPBOARD = 11,
    ACT_DESKTOPS  = 12,
};

enum TrayMenuId {
    IDM_CONTROLS  = 9001,
    IDM_NETWORK   = 9002,
    IDM_SOUND     = 9003,
    IDM_DISPLAY   = 9004,
    IDM_PROJECT   = 9005,
    IDM_CLIP      = 9006,
    IDM_EMOJI     = 9007,
    IDM_CLIPBOARD = 9008,
    IDM_DESKTOPS  = 9009,
    IDM_CLOCK     = 9010,
    IDM_UPDATE    = 9011,
    IDM_DEFENDER  = 9012,
    IDM_DEFAULTAPPS = 9013,
    IDM_RECORDER  = 9014,
    IDM_CAMERA    = 9015,
    IDM_TWEAKS    = 9016,
    IDM_SHELLS    = 9017,
    IDM_UWP       = 9018,
    IDM_HUB       = 9019,
    IDM_HOOK_TOGGLE = 9020,
    IDM_STARTUP_TOGGLE = 9021,
    IDM_EXIT      = 9099,
};

enum HotkeyId {
    HK_CONTROLS  = 1,
    HK_NETWORK   = 2,
    HK_CLIP      = 3,
    HK_PROJECT   = 4,
    HK_EMOJI     = 5,
    HK_HUB       = 6,
    HK_CLIPBOARD = 7,
    HK_DESKTOPS  = 8,
};

static const wchar_t* kRunKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* kRunValName = L"Win32BridgeTray";

// Globals needed by the low-level mouse hook callback
static HWND   g_tray_hwnd = nullptr;
static HHOOK  g_mouse_hook = nullptr;
static bool   g_intercept_enabled = true;
static UINT   g_msg_taskbar_created = 0;
static bool   g_using_clip_listener = false;
static HWND   g_next_clip_viewer = nullptr;

bool is_startup_enabled() {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_READ, &hk) != ERROR_SUCCESS) return false;
    DWORD type = 0, cb = 0;
    bool present = (RegQueryValueExW(hk, kRunValName, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return present;
}

void set_startup_enabled(bool enable) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) {
        return;
    }
    if (enable) {
        std::wstring cmd = L"\"" + get_exe_path() + L"\" --tray";
        DWORD cb = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
        RegSetValueExW(hk, kRunValName, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()), cb);
    } else {
        RegDeleteValueW(hk, kRunValName);
    }
    RegCloseKey(hk);
}

void capture_clipboard_on_change() {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(nullptr)) return;
    HANDLE hd = GetClipboardData(CF_UNICODETEXT);
    if (hd) {
        const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hd));
        if (ptr && ptr[0]) {
            std::wstring txt(ptr);
            GlobalUnlock(hd);
            CloseClipboard();
            if (txt.size() <= 65536) {
                UserConfig cfg = load_config_file(get_config_path_utf8());
                append_clipboard_history(txt, cfg.clipboard_max_items);
            }
            return;
        }
        if (ptr) GlobalUnlock(hd);
    }
    CloseClipboard();
}

void dispatch_tray_action(int act) {
    switch (act) {
        case ACT_CONTROLS:  launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-controls"); break;
        case ACT_NETWORK:   launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-net"); break;
        case ACT_CLOCK:     launch_sibling_exe(L"Win32Bridge.exe", L"--applet clock"); break;
        case ACT_SOUND:     launch_sibling_exe(L"Win32Bridge.exe", L"--applet sound"); break;
        case ACT_PROJECT:   launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-project"); break;
        case ACT_CLIP:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-clip"); break;
        case ACT_EMOJI:     launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-emoji"); break;
        case ACT_UPDATE:    launch_sibling_exe(L"Win32Bridge.exe", L"--applet update"); break;
        case ACT_DEFENDER:  launch_sibling_exe(L"Win32Bridge.exe", L"--applet defender"); break;
        case ACT_HUB:       launch_sibling_exe(L"Win32Bridge.exe", L"--applet hub"); break;
        case ACT_CLIPBOARD: launch_sibling_exe(L"Win32Bridge.exe", L"--applet clipboard"); break;
        case ACT_DESKTOPS:  launch_sibling_exe(L"Win32Bridge.exe", L"--applet desktops"); break;
    }
}

// Lightweight WH_MOUSE_LL interceptor for Win10/11 taskbar Clock & Quick Settings clicks.
// Never touches normal user tray icons (ToolbarWindow32) or Show Desktop strip.
LRESULT CALLBACK low_level_mouse_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_LBUTTONDOWN && g_intercept_enabled && g_tray_hwnd) {
        if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) == 0) {
            auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
            HWND target = WindowFromPoint(ms->pt);
            if (target) {
                HWND root = GetAncestor(target, GA_ROOT);
                wchar_t root_cls[64] = {};
                if (root) GetClassNameW(root, root_cls, 63);

                if (wcscmp(root_cls, L"Shell_TrayWnd") == 0 || wcscmp(root_cls, L"Shell_SecondaryTrayWnd") == 0) {
                    wchar_t cls[96] = {};
                    GetClassNameW(target, cls, 95);

                    if (wcscmp(cls, L"TrayClockWClass") == 0) {
                        PostMessageW(g_tray_hwnd, WM_INTERCEPT_ACT, ACT_CLOCK, 0);
                        return 1;
                    }
                    if (wcscmp(cls, L"TrayButton") == 0) {
                        PostMessageW(g_tray_hwnd, WM_INTERCEPT_ACT, ACT_CONTROLS, 0);
                        return 1;
                    }
                    if (wcsstr(cls, L"InputSite") != nullptr ||
                        wcsstr(cls, L"DesktopWindowContentBridge") != nullptr ||
                        wcscmp(cls, L"SystemTray_Main") == 0) {
                        HWND notify = FindWindowExW(root, nullptr, L"TrayNotifyWnd", nullptr);
                        if (notify) {
                            RECT nr = {};
                            GetWindowRect(notify, &nr);
                            if (PtInRect(&nr, ms->pt)) {
                                if (ms->pt.x >= nr.right - 12) {
                                    return CallNextHookEx(g_mouse_hook, code, wp, lp);
                                }
                                int dist_from_right = nr.right - ms->pt.x;
                                if (dist_from_right <= 92) {
                                    PostMessageW(g_tray_hwnd, WM_INTERCEPT_ACT, ACT_CLOCK, 0);
                                    return 1;
                                }
                                if (dist_from_right <= 190) {
                                    PostMessageW(g_tray_hwnd, WM_INTERCEPT_ACT, ACT_CONTROLS, 0);
                                    return 1;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return CallNextHookEx(g_mouse_hook, code, wp, lp);
}

void add_tray_icon(HWND hwnd) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY_ICON;
    nid.hIcon = get_app_icon(GetModuleHandleW(nullptr), true);
    wcsncpy(nid.szTip, L"Win32Bridge v3.0.0 — Left: Quick Controls | Mid: Wi-Fi | Right: Menu", 127);
    Shell_NotifyIconW(NIM_ADD, &nid);
}

void remove_tray_icon(HWND hwnd) {
    NOTIFYICONDATAW nid = {};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void show_tray_menu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, IDM_CONTROLS,    L"Quick Controls && Notifications\tCtrl+Alt+A");
    AppendMenuW(menu, MF_STRING, IDM_NETWORK,     L"Available Networks Flyout\tCtrl+Alt+N");
    AppendMenuW(menu, MF_STRING, IDM_CLIPBOARD,   L"Clipboard History\tCtrl+Alt+V");
    AppendMenuW(menu, MF_STRING, IDM_DESKTOPS,    L"Virtual Desktops && Windows\tCtrl+Alt+T");
    AppendMenuW(menu, MF_STRING, IDM_CLIP,        L"ScreenClip && Annotate\tCtrl+Alt+S");
    AppendMenuW(menu, MF_STRING, IDM_PROJECT,     L"Display Projection\tCtrl+Alt+P");
    AppendMenuW(menu, MF_STRING, IDM_EMOJI,       L"Emoji && Symbol Picker\tCtrl+Alt+E");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    HMENU pwr_sub = CreatePopupMenu();
    if (pwr_sub) {
        AppendMenuW(pwr_sub, MF_STRING, 9050, L"Balanced");
        AppendMenuW(pwr_sub, MF_STRING, 9051, L"High Performance");
        AppendMenuW(pwr_sub, MF_STRING, 9052, L"Power Saver");
        AppendMenuW(pwr_sub, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(pwr_sub, MF_STRING, 9053, L"Open Power, CPU && Drive Health...");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(pwr_sub), L"Power Plan Switcher");
    }

    AppendMenuW(menu, MF_STRING, IDM_SOUND,       L"Sound, VU Meter && Devices (WASAPI)");
    AppendMenuW(menu, MF_STRING, IDM_DISPLAY,     L"Display, HDR && DPI Scale");
    AppendMenuW(menu, MF_STRING, IDM_DEFAULTAPPS, L"Default Apps && File Associations");
    AppendMenuW(menu, MF_STRING, IDM_CLOCK,       L"Clock, Stopwatch && Timer");
    AppendMenuW(menu, MF_STRING, IDM_RECORDER,    L"Sound Recorder (WAV)");
    AppendMenuW(menu, MF_STRING, IDM_CAMERA,      L"Webcam Snapshot");
    AppendMenuW(menu, MF_STRING, IDM_UPDATE,      L"Windows Update && Policy Controller");
    AppendMenuW(menu, MF_STRING, IDM_DEFENDER,    L"Windows Defender (WMI)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 9054,            L"Performance, DNS && GPU Latency...");
    AppendMenuW(menu, MF_STRING, 9055,            L"Windows Rescue, Cleaner && Snapshots...");
    AppendMenuW(menu, MF_STRING, 9056,            L"Disk Space, Context Menu && Accounts...");
    AppendMenuW(menu, MF_STRING, IDM_TWEAKS,      L"Win11 Fixes, I/O && Classic Tweaks...");
    AppendMenuW(menu, MF_STRING, IDM_SHELLS,      L"Multi-Shell Companion Bridge (Any Shell)...");
    AppendMenuW(menu, MF_STRING, IDM_UWP,         L"UWP Rename / Disable / Remove Manager...");
    AppendMenuW(menu, MF_STRING, IDM_HUB,         L"Open Win32Bridge Hub...\tCtrl+Alt+W");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_intercept_enabled ? MF_CHECKED : 0),
                IDM_HOOK_TOGGLE, L"Intercept Taskbar Quick Settings && Clock (Shift bypasses)");
    AppendMenuW(menu, MF_STRING | (is_startup_enabled() ? MF_CHECKED : 0),
                IDM_STARTUP_TOGGLE, L"Start Tray Companion with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT,        L"Exit Win32Bridge Tray");

    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK tray_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == g_msg_taskbar_created && g_msg_taskbar_created != 0) {
        add_tray_icon(hwnd);
        return 0;
    }
    if (msg == W32B_WM_CLIPUPDATE) {
        capture_clipboard_on_change();
        return 0;
    }

    switch (msg) {
        case WM_CREATE: {
            g_tray_hwnd = hwnd;
            add_tray_icon(hwnd);
            g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, low_level_mouse_proc, GetModuleHandleW(nullptr), 0);

            // Dynamic AddClipboardFormatListener (Vista+) with SetClipboardViewer fallback (WinXP SP3)
            HMODULE u32 = GetModuleHandleW(L"user32.dll");
            using AddClipFn = BOOL(WINAPI*)(HWND);
            auto pAddClip = u32 ? reinterpret_cast<AddClipFn>(GetProcAddress(u32, "AddClipboardFormatListener")) : nullptr;
            if (pAddClip && pAddClip(hwnd)) {
                g_using_clip_listener = true;
            } else {
                g_using_clip_listener = false;
                g_next_clip_viewer = SetClipboardViewer(hwnd);
            }

            RegisterHotKey(hwnd, HK_CONTROLS,  MOD_CONTROL | MOD_ALT, 'A');
            RegisterHotKey(hwnd, HK_NETWORK,   MOD_CONTROL | MOD_ALT, 'N');
            RegisterHotKey(hwnd, HK_CLIP,      MOD_CONTROL | MOD_ALT, 'S');
            RegisterHotKey(hwnd, HK_PROJECT,   MOD_CONTROL | MOD_ALT, 'P');
            RegisterHotKey(hwnd, HK_EMOJI,     MOD_CONTROL | MOD_ALT, 'E');
            RegisterHotKey(hwnd, HK_HUB,       MOD_CONTROL | MOD_ALT, 'W');
            RegisterHotKey(hwnd, HK_CLIPBOARD, MOD_CONTROL | MOD_ALT, 'V');
            RegisterHotKey(hwnd, HK_DESKTOPS,  MOD_CONTROL | MOD_ALT, 'T');
            append_notification_log(L"Win32Bridge Tray", L"Tray Companion started (Clipboard History & hotkeys active).");
            return 0;
        }

        case WM_DRAWCLIPBOARD:
            if (!g_using_clip_listener) {
                capture_clipboard_on_change();
                if (g_next_clip_viewer) SendMessageW(g_next_clip_viewer, msg, wp, lp);
            }
            return 0;

        case WM_CHANGECBCHAIN:
            if (!g_using_clip_listener) {
                if (reinterpret_cast<HWND>(wp) == g_next_clip_viewer) {
                    g_next_clip_viewer = reinterpret_cast<HWND>(lp);
                } else if (g_next_clip_viewer) {
                    SendMessageW(g_next_clip_viewer, msg, wp, lp);
                }
            }
            return 0;

        case WM_INTERCEPT_ACT:
            dispatch_tray_action(static_cast<int>(wp));
            return 0;

        case WM_HOTKEY:
            switch (wp) {
                case HK_CONTROLS:  dispatch_tray_action(ACT_CONTROLS); break;
                case HK_NETWORK:   dispatch_tray_action(ACT_NETWORK); break;
                case HK_CLIP:      dispatch_tray_action(ACT_CLIP); break;
                case HK_PROJECT:   dispatch_tray_action(ACT_PROJECT); break;
                case HK_EMOJI:     dispatch_tray_action(ACT_EMOJI); break;
                case HK_HUB:       dispatch_tray_action(ACT_HUB); break;
                case HK_CLIPBOARD: dispatch_tray_action(ACT_CLIPBOARD); break;
                case HK_DESKTOPS:  dispatch_tray_action(ACT_DESKTOPS); break;
            }
            return 0;

        case WM_TRAY_ICON:
            if (lp == WM_LBUTTONUP) {
                dispatch_tray_action(ACT_CONTROLS);
            } else if (lp == WM_MBUTTONUP) {
                dispatch_tray_action(ACT_NETWORK);
            } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                show_tray_menu(hwnd);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDM_CONTROLS:    dispatch_tray_action(ACT_CONTROLS); break;
                case IDM_NETWORK:     dispatch_tray_action(ACT_NETWORK); break;
                case IDM_CLIPBOARD:   dispatch_tray_action(ACT_CLIPBOARD); break;
                case IDM_DESKTOPS:    dispatch_tray_action(ACT_DESKTOPS); break;
                case IDM_SOUND:       dispatch_tray_action(ACT_SOUND); break;
                case IDM_DISPLAY:     launch_sibling_exe(L"Win32Bridge.exe", L"--applet display"); break;
                case IDM_PROJECT:     dispatch_tray_action(ACT_PROJECT); break;
                case IDM_CLIP:        dispatch_tray_action(ACT_CLIP); break;
                case IDM_EMOJI:       dispatch_tray_action(ACT_EMOJI); break;
                case IDM_DEFAULTAPPS: launch_sibling_exe(L"Win32Bridge.exe", L"--applet defaultapps"); break;
                case IDM_CLOCK:       dispatch_tray_action(ACT_CLOCK); break;
                case IDM_RECORDER:    launch_sibling_exe(L"Win32Bridge.exe", L"--applet recorder"); break;
                case IDM_CAMERA:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet camera"); break;
                case IDM_UPDATE:      dispatch_tray_action(ACT_UPDATE); break;
                case IDM_DEFENDER:    dispatch_tray_action(ACT_DEFENDER); break;
                case 9050: { std::string cap; run_hidden_command_capture(L"\"" + resolve_native_system_exe(L"powercfg.exe") + L"\" /setactive 381b4222-f694-41f0-9685-ff5bb260df2e", cap, 4000); break; }
                case 9051: { std::string cap; run_hidden_command_capture(L"\"" + resolve_native_system_exe(L"powercfg.exe") + L"\" /setactive 8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c", cap, 4000); break; }
                case 9052: { std::string cap; run_hidden_command_capture(L"\"" + resolve_native_system_exe(L"powercfg.exe") + L"\" /setactive a1841308-3541-4fab-bc81-f71556f20b4a", cap, 4000); break; }
                case 9053: launch_sibling_exe(L"Win32Bridge.exe", L"--applet power"); break;
                case 9054: launch_sibling_exe(L"Win32Bridge.exe", L"--applet perf"); break;
                case 9055: launch_sibling_exe(L"Win32Bridge.exe", L"--applet rescue"); break;
                case 9056: launch_sibling_exe(L"Win32Bridge.exe", L"--applet diskspace"); break;
                case IDM_TWEAKS:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet tweaks"); break;
                case IDM_SHELLS:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet shells"); break;
                case IDM_UWP:         launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp"); break;
                case IDM_HUB:         dispatch_tray_action(ACT_HUB); break;
                case IDM_HOOK_TOGGLE:
                    g_intercept_enabled = !g_intercept_enabled;
                    break;
                case IDM_STARTUP_TOGGLE:
                    set_startup_enabled(!is_startup_enabled());
                    break;
                case IDM_EXIT:
                    DestroyWindow(hwnd);
                    break;
            }
            return 0;

        case WM_DESTROY: {
            for (int id = HK_CONTROLS; id <= HK_DESKTOPS; ++id) UnregisterHotKey(hwnd, id);
            if (g_using_clip_listener) {
                HMODULE u32 = GetModuleHandleW(L"user32.dll");
                using RemClipFn = BOOL(WINAPI*)(HWND);
                auto pRem = u32 ? reinterpret_cast<RemClipFn>(GetProcAddress(u32, "RemoveClipboardFormatListener")) : nullptr;
                if (pRem) pRem(hwnd);
            } else {
                ChangeClipboardChain(hwnd, g_next_clip_viewer);
            }
            if (g_mouse_hook) {
                UnhookWindowsHookEx(g_mouse_hook);
                g_mouse_hook = nullptr;
            }
            remove_tray_icon(hwnd);
            g_tray_hwnd = nullptr;
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_tray_companion(HINSTANCE hInst) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\Win32Bridge_TrayCompanion_v1");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0; // Already running
    }

    g_msg_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = tray_wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"W32B_TrayCompanion";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge Tray Companion",
        WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, hInst, nullptr);
    if (!hwnd) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mutex) CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}

} // namespace w32b

#endif // _WIN32
