#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum QcCtrl {
    ID_QC_VOL_SLIDER = 7101,
    ID_QC_VOL_MUTE = 7102,
    ID_QC_BRIGHT_SLIDER = 7103,
    ID_QC_NIGHT = 7104,
    ID_QC_WIFI = 7105,
    ID_QC_PROJECT = 7106,
    ID_QC_CLIP = 7107,
    ID_QC_SOUND = 7108,
    ID_QC_SLEEP = 7109,
    ID_QC_CPL = 7110,
    ID_QC_CLOSE = 7111,
    ID_QC_CLIPBOARD = 7112,
    ID_QC_DESKTOPS = 7113,
    ID_QC_NOTIF_LIST = 7114,
    ID_QC_NOTIF_TEST = 7115,
    ID_QC_NOTIF_CLEAR = 7116,
};

struct QcState {
    HINSTANCE hInst = nullptr;
    HWND vol_slider = nullptr;
    HWND vol_mute = nullptr;
    HWND bright_slider = nullptr;
    HWND chk_night = nullptr;
    HWND lb_notifs = nullptr;
    IAudioEndpointVolume* ep_vol = nullptr;

    ~QcState() {
        if (ep_vol) ep_vol->Release();
    }
};

void trigger_sleep_dynamic() {
    HMODULE mod = LoadLibraryW(L"powrprof.dll");
    if (!mod) return;
    using SetSuspendFn = BOOLEAN(WINAPI*)(BOOLEAN, BOOLEAN, BOOLEAN);
    auto fn = reinterpret_cast<SetSuspendFn>(GetProcAddress(mod, "SetSuspendState"));
    if (fn) fn(FALSE, FALSE, FALSE);
    FreeLibrary(mod);
}

void reload_notifications(QcState* st) {
    if (!st->lb_notifs) return;
    SendMessageW(st->lb_notifs, LB_RESETCONTENT, 0, 0);
    auto items = load_notification_log();
    if (items.empty()) {
        SendMessageW(st->lb_notifs, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(L"(No recent notifications yet)"));
    } else {
        for (const auto& s : items) {
            SendMessageW(st->lb_notifs, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        }
    }
}

void set_monitor_brightness_pct(int pct) {
    pct = std::max(5, std::min(100, pct));
    // Try DDC/CI via dxva2.dll dynamically
    HMODULE dxva = LoadLibraryW(L"dxva2.dll");
    bool applied = false;
    if (dxva) {
        auto pGetNum = reinterpret_cast<decltype(&GetNumberOfPhysicalMonitorsFromHMONITOR)>(
            GetProcAddress(dxva, "GetNumberOfPhysicalMonitorsFromHMONITOR"));
        auto pGetPhys = reinterpret_cast<decltype(&GetPhysicalMonitorsFromHMONITOR)>(
            GetProcAddress(dxva, "GetPhysicalMonitorsFromHMONITOR"));
        auto pSetBright = reinterpret_cast<decltype(&SetMonitorBrightness)>(
            GetProcAddress(dxva, "SetMonitorBrightness"));
        auto pDestroy = reinterpret_cast<decltype(&DestroyPhysicalMonitors)>(
            GetProcAddress(dxva, "DestroyPhysicalMonitors"));

        if (pGetNum && pGetPhys && pSetBright && pDestroy) {
            HMONITOR hm = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
            DWORD num = 0;
            if (pGetNum(hm, &num) && num > 0 && num <= 8) {
                PHYSICAL_MONITOR mons[8] = {};
                if (pGetPhys(hm, num, mons)) {
                    for (DWORD i = 0; i < num; ++i) {
                        if (pSetBright(mons[i].hPhysicalMonitor, static_cast<DWORD>(pct))) {
                            applied = true;
                        }
                    }
                    pDestroy(num, mons);
                }
            }
        }
        FreeLibrary(dxva);
    }

    // Software gamma brightness fallback when DDC/CI is unsupported
    if (!applied) {
        double scale = 0.25 + 0.75 * (pct / 100.0);
        WORD ramp[3][256];
        for (int i = 0; i < 256; ++i) {
            WORD v = static_cast<WORD>(std::min(65535.0, (i / 255.0) * 65535.0 * scale));
            ramp[0][i] = ramp[1][i] = ramp[2][i] = v;
        }
        HDC dc = GetDC(nullptr);
        if (dc) {
            SetDeviceGammaRamp(dc, ramp);
            ReleaseDC(nullptr, dc);
        }
    }
}

void set_night_light(bool on) {
    WORD ramp[3][256];
    for (int i = 0; i < 256; ++i) {
        double base = (i / 255.0) * 65535.0;
        ramp[0][i] = static_cast<WORD>(base);
        ramp[1][i] = static_cast<WORD>(base * (on ? 0.80 : 1.0));
        ramp[2][i] = static_cast<WORD>(base * (on ? 0.52 : 1.0));
    }
    HDC dc = GetDC(nullptr);
    if (dc) {
        SetDeviceGammaRamp(dc, ramp);
        ReleaseDC(nullptr, dc);
    }
}

void init_volume(QcState* st) {
    IMMDeviceEnumerator* en = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&en))) || !en) {
        return;
    }
    IMMDevice* dev = nullptr;
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) && dev) {
        if (SUCCEEDED(dev->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&st->ep_vol))) && st->ep_vol) {
            float v = 0.5f;
            BOOL m = FALSE;
            st->ep_vol->GetMasterVolumeLevelScalar(&v);
            st->ep_vol->GetMute(&m);
            SendMessageW(st->vol_slider, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(v * 100.0f)));
            SendMessageW(st->vol_mute, BM_SETCHECK, m ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        dev->Release();
    }
    en->Release();
}

LRESULT CALLBACK qc_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<QcState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<QcState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND title = CreateWindowExW(0, L"STATIC", L"Quick actions && Win32 alerts (Esc closes):",
                WS_CHILD | WS_VISIBLE, 12, 10, 300, 20, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                348, 6, 26, 22, hwnd, reinterpret_cast<HMENU>(ID_QC_CLOSE), st->hInst, nullptr);

            // Quick toggle grid (4x2)
            HWND q1 = CreateWindowExW(0, L"BUTTON", L"Wi-Fi",         WS_CHILD | WS_VISIBLE, 12, 36, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_WIFI), st->hInst, nullptr);
            HWND q2 = CreateWindowExW(0, L"BUTTON", L"Project",       WS_CHILD | WS_VISIBLE, 104, 36, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_PROJECT), st->hInst, nullptr);
            HWND q3 = CreateWindowExW(0, L"BUTTON", L"Screen Clip",   WS_CHILD | WS_VISIBLE, 196, 36, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_CLIP), st->hInst, nullptr);
            HWND q4 = CreateWindowExW(0, L"BUTTON", L"Clipboard",     WS_CHILD | WS_VISIBLE, 288, 36, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_CLIPBOARD), st->hInst, nullptr);

            HWND q5 = CreateWindowExW(0, L"BUTTON", L"Sound Mixer",   WS_CHILD | WS_VISIBLE, 12, 80, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_SOUND), st->hInst, nullptr);
            HWND q6 = CreateWindowExW(0, L"BUTTON", L"Desktops",      WS_CHILD | WS_VISIBLE, 104, 80, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_DESKTOPS), st->hInst, nullptr);
            HWND q7 = CreateWindowExW(0, L"BUTTON", L"Sleep PC",      WS_CHILD | WS_VISIBLE, 196, 80, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_SLEEP), st->hInst, nullptr);
            HWND q8 = CreateWindowExW(0, L"BUTTON", L"Control Panel", WS_CHILD | WS_VISIBLE, 288, 80, 86, 38, hwnd, reinterpret_cast<HMENU>(ID_QC_CPL), st->hInst, nullptr);

            // Volume slider
            CreateWindowExW(0, L"STATIC", L"Volume:", WS_CHILD | WS_VISIBLE, 12, 132, 65, 20, hwnd, nullptr, st->hInst, nullptr);
            st->vol_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_HORZ,
                80, 128, 222, 28, hwnd, reinterpret_cast<HMENU>(ID_QC_VOL_SLIDER), st->hInst, nullptr);
            SendMessageW(st->vol_slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            st->vol_mute = CreateWindowExW(0, L"BUTTON", L"Mute", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                310, 130, 62, 22, hwnd, reinterpret_cast<HMENU>(ID_QC_VOL_MUTE), st->hInst, nullptr);

            // Brightness slider
            CreateWindowExW(0, L"STATIC", L"Brightness:", WS_CHILD | WS_VISIBLE, 12, 166, 65, 20, hwnd, nullptr, st->hInst, nullptr);
            st->bright_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"", WS_CHILD | WS_VISIBLE | TBS_HORZ,
                80, 162, 294, 28, hwnd, reinterpret_cast<HMENU>(ID_QC_BRIGHT_SLIDER), st->hInst, nullptr);
            SendMessageW(st->bright_slider, TBM_SETRANGE, TRUE, MAKELONG(10, 100));
            SendMessageW(st->bright_slider, TBM_SETPOS, TRUE, 100);

            st->chk_night = CreateWindowExW(0, L"BUTTON", L"Night Light (Warm Color Gamma)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 12, 198, 260, 22,
                hwnd, reinterpret_cast<HMENU>(ID_QC_NIGHT), st->hInst, nullptr);

            // Classic Notification Log (replaces Action Center notifications pane)
            CreateWindowExW(0, L"STATIC", L"Recent Notifications:", WS_CHILD | WS_VISIBLE,
                12, 228, 170, 20, hwnd, nullptr, st->hInst, nullptr);
            HWND b_ntest = CreateWindowExW(0, L"BUTTON", L"Test Toast", WS_CHILD | WS_VISIBLE,
                224, 224, 78, 24, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_TEST), st->hInst, nullptr);
            HWND b_nclr  = CreateWindowExW(0, L"BUTTON", L"Clear Log",  WS_CHILD | WS_VISIBLE,
                308, 224, 66, 24, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_CLEAR), st->hInst, nullptr);

            st->lb_notifs = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
                12, 252, 362, 108, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_LIST), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, q1, L"Open Available Wi-Fi Networks popup.");
            add_tooltip(tip, hwnd, q2, L"Switch between single monitor, Duplicate, or Extend mode.");
            add_tooltip(tip, hwnd, q3, L"Capture and annotate a region of your screen.");
            add_tooltip(tip, hwnd, q4, L"Open Win32 Clipboard History (Ctrl+Alt+V).");
            add_tooltip(tip, hwnd, q5, L"Open the Per-App Volume Mixer & VU Meter (WASAPI).");
            add_tooltip(tip, hwnd, q6, L"Open Virtual Desktops & Window Switcher (Ctrl+Alt+T).");
            add_tooltip(tip, hwnd, q7, L"Put this computer to sleep immediately.");
            add_tooltip(tip, hwnd, q8, L"Open the classic Windows Control Panel.");
            add_tooltip(tip, hwnd, st->vol_slider,    L"Drag to change master system volume.");
            add_tooltip(tip, hwnd, st->bright_slider, L"Adjust monitor brightness (DDC/CI hardware or software gamma fallback).");
            add_tooltip(tip, hwnd, st->chk_night,     L"Toggle warm color tint to reduce eye strain at night.");
            add_tooltip(tip, hwnd, b_ntest, L"Log a test notification entry to verify the Action Center log.");
            add_tooltip(tip, hwnd, b_nclr,  L"Clear all saved entries from the notification log.");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            init_volume(st);
            reload_notifications(st);
            return 0;
        }

        case WM_HSCROLL: {
            HWND src = reinterpret_cast<HWND>(lp);
            if (src == st->vol_slider && st->ep_vol) {
                int v = static_cast<int>(SendMessageW(st->vol_slider, TBM_GETPOS, 0, 0));
                st->ep_vol->SetMasterVolumeLevelScalar(v / 100.0f, nullptr);
            } else if (src == st->bright_slider) {
                int b = static_cast<int>(SendMessageW(st->bright_slider, TBM_GETPOS, 0, 0));
                set_monitor_brightness_pct(b);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(hwnd);
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_QC_CLOSE: DestroyWindow(hwnd); break;
                case ID_QC_VOL_MUTE:
                    if (st->ep_vol) {
                        st->ep_vol->SetMute(SendMessageW(st->vol_mute, BM_GETCHECK, 0, 0) == BST_CHECKED, nullptr);
                    }
                    break;
                case ID_QC_NIGHT:
                    set_night_light(SendMessageW(st->chk_night, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    break;
                case ID_QC_WIFI:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-net"); DestroyWindow(hwnd); break;
                case ID_QC_PROJECT:   launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-project"); DestroyWindow(hwnd); break;
                case ID_QC_CLIP:      launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-clip"); DestroyWindow(hwnd); break;
                case ID_QC_CLIPBOARD: launch_sibling_exe(L"Win32Bridge.exe", L"--applet clipboard"); DestroyWindow(hwnd); break;
                case ID_QC_SOUND:     launch_sibling_exe(L"Win32Bridge.exe", L"--applet sound"); DestroyWindow(hwnd); break;
                case ID_QC_DESKTOPS:  launch_sibling_exe(L"Win32Bridge.exe", L"--applet desktops"); DestroyWindow(hwnd); break;
                case ID_QC_CPL:       launch_shell_command(L"control.exe"); DestroyWindow(hwnd); break;
                case ID_QC_SLEEP:     trigger_sleep_dynamic(); DestroyWindow(hwnd); break;
                case ID_QC_NOTIF_TEST:
                    append_notification_log(L"Win32Bridge", L"Classic Notification Center is active.");
                    reload_notifications(st);
                    break;
                case ID_QC_NOTIF_CLEAR:
                    clear_notification_log();
                    reload_notifications(st);
                    break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_quickcontrols(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = qc_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_QuickControls";
    RegisterClassExW(&wc);

    QcState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Quick Controls",
        WS_POPUP | WS_BORDER,
        0, 0, 388, 374, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst, L"Quick Controls & Notifications", L"", true);
    position_bottom_right_flyout(hwnd, 388, 374 + kCompactHeaderH);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
