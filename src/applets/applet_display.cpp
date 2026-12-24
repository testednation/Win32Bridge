#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum DisplayCtrl {
    ID_LV_MONITORS = 3001,
    ID_CB_MODES = 3002,
    ID_BTN_APPLY_MODE = 3003,
    ID_SLIDER_WARMTH = 3004,
    ID_LBL_WARMTH = 3005,
    ID_BTN_RESET_GAMMA = 3006,
    ID_BTN_PROJECT = 3007,
    ID_BTN_DESKCPL = 3008,
    ID_LBL_STATUS = 3009,
};

struct MonitorEntry {
    std::wstring device_name;
    std::wstring friendly_name;
    DEVMODEW current_mode = {};
    std::vector<DEVMODEW> modes;
};

struct DisplayState {
    HINSTANCE hInst = nullptr;
    HWND lv_monitors = nullptr;
    HWND cb_modes = nullptr;
    HWND slider_warmth = nullptr;
    HWND lbl_warmth = nullptr;
    HWND lbl_status = nullptr;
    std::vector<MonitorEntry> monitors;
};

bool apply_gamma_warmth(int warmth_pct) {
    // warmth_pct: 0 = neutral 6500K, 100 = strong warm Night Light (~2700K)
    double t = std::max(0, std::min(100, warmth_pct)) / 100.0;
    double r_mul = 1.0;
    double g_mul = 1.0 - 0.28 * t;
    double b_mul = 1.0 - 0.62 * t;

    WORD ramp[3][256];
    for (int i = 0; i < 256; ++i) {
        double base = (i / 255.0) * 65535.0;
        ramp[0][i] = static_cast<WORD>(std::min(65535.0, base * r_mul));
        ramp[1][i] = static_cast<WORD>(std::min(65535.0, base * g_mul));
        ramp[2][i] = static_cast<WORD>(std::min(65535.0, base * b_mul));
    }

    HDC dc = GetDC(nullptr);
    if (!dc) return false;
    BOOL ok = SetDeviceGammaRamp(dc, ramp);
    ReleaseDC(nullptr, dc);
    return ok != FALSE;
}

void enumerate_monitors(DisplayState* st) {
    st->monitors.clear();
    ListView_DeleteAllItems(st->lv_monitors);

    DISPLAY_DEVICEW dd = {};
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
        if (!(dd.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP)) continue;

        MonitorEntry me;
        me.device_name = dd.DeviceName;
        me.friendly_name = dd.DeviceString;

        DISPLAY_DEVICEW mon = {};
        mon.cb = sizeof(mon);
        if (EnumDisplayDevicesW(dd.DeviceName, 0, &mon, 0) && mon.DeviceString[0] != L'\0') {
            me.friendly_name = mon.DeviceString;
        }

        me.current_mode.dmSize = sizeof(DEVMODEW);
        EnumDisplaySettingsExW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &me.current_mode, 0);

        // Collect unique (W x H @ Hz) 32-bpp modes
        DEVMODEW dm = {};
        dm.dmSize = sizeof(dm);
        for (DWORD m = 0; EnumDisplaySettingsExW(dd.DeviceName, m, &dm, 0); ++m) {
            if (dm.dmBitsPerPel < 32) continue;
            bool dup = false;
            for (const auto& ex : me.modes) {
                if (ex.dmPelsWidth == dm.dmPelsWidth &&
                    ex.dmPelsHeight == dm.dmPelsHeight &&
                    ex.dmDisplayFrequency == dm.dmDisplayFrequency) {
                    dup = true;
                    break;
                }
            }
            if (!dup) me.modes.push_back(dm);
        }
        std::sort(me.modes.begin(), me.modes.end(), [](const DEVMODEW& a, const DEVMODEW& b) {
            if (a.dmPelsWidth != b.dmPelsWidth) return a.dmPelsWidth > b.dmPelsWidth;
            if (a.dmPelsHeight != b.dmPelsHeight) return a.dmPelsHeight > b.dmPelsHeight;
            return a.dmDisplayFrequency > b.dmDisplayFrequency;
        });

        size_t idx = st->monitors.size();
        st->monitors.push_back(me);

        std::wstring res = std::to_wstring(me.current_mode.dmPelsWidth) + L" x " +
                           std::to_wstring(me.current_mode.dmPelsHeight);
        std::wstring hz = std::to_wstring(me.current_mode.dmDisplayFrequency) + L" Hz";
        std::wstring primary = (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) ? L"Primary" : L"Secondary";
        lv_add_row(st->lv_monitors, {me.device_name, me.friendly_name, res, hz, primary}, static_cast<LPARAM>(idx));
    }
}

void populate_modes_for_selected(DisplayState* st) {
    SendMessageW(st->cb_modes, CB_RESETCONTENT, 0, 0);
    int sel = ListView_GetNextItem(st->lv_monitors, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->monitors.size()) return;
    const auto& mon = st->monitors[static_cast<size_t>(sel)];
    int active_idx = 0;
    for (size_t i = 0; i < mon.modes.size(); ++i) {
        const auto& m = mon.modes[i];
        std::wstring label = std::to_wstring(m.dmPelsWidth) + L" x " +
                             std::to_wstring(m.dmPelsHeight) + L" @ " +
                             std::to_wstring(m.dmDisplayFrequency) + L" Hz (32-bit)";
        SendMessageW(st->cb_modes, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (m.dmPelsWidth == mon.current_mode.dmPelsWidth &&
            m.dmPelsHeight == mon.current_mode.dmPelsHeight &&
            m.dmDisplayFrequency == mon.current_mode.dmDisplayFrequency) {
            active_idx = static_cast<int>(i);
        }
    }
    SendMessageW(st->cb_modes, CB_SETCURSEL, active_idx, 0);
}

LRESULT CALLBACK display_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DisplayState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DisplayState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC", L"Attached Displays (Win32 DisplayConfig / EnumDisplaySettings):",
                WS_CHILD | WS_VISIBLE, 14, 12, 520, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv_monitors = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 36, 650, 145, hwnd, reinterpret_cast<HMENU>(ID_LV_MONITORS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_monitors, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_monitors, 0, L"Device", 110);
            lv_add_column(st->lv_monitors, 1, L"Monitor / Adapter", 230);
            lv_add_column(st->lv_monitors, 2, L"Resolution", 115);
            lv_add_column(st->lv_monitors, 3, L"Refresh", 85);
            lv_add_column(st->lv_monitors, 4, L"Role", 90);

            CreateWindowExW(0, L"STATIC", L"Resolution && Refresh Rate:", WS_CHILD | WS_VISIBLE, 14, 196, 160, 22, hwnd, nullptr, st->hInst, nullptr);
            st->cb_modes = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                180, 192, 310, 220, hwnd, reinterpret_cast<HMENU>(ID_CB_MODES), st->hInst, nullptr);
            HWND b_app = CreateWindowExW(0, L"BUTTON", L"Apply Mode", WS_CHILD | WS_VISIBLE,
                502, 191, 162, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_APPLY_MODE), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Night Light / Color Warmth (GDI Gamma Ramp):",
                WS_CHILD | WS_VISIBLE, 14, 240, 340, 20, hwnd, nullptr, st->hInst, nullptr);
            st->slider_warmth = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS,
                14, 264, 420, 30, hwnd, reinterpret_cast<HMENU>(ID_SLIDER_WARMTH), st->hInst, nullptr);
            SendMessageW(st->slider_warmth, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->slider_warmth, TBM_SETTICFREQ, 10, 0);

            st->lbl_warmth = CreateWindowExW(0, L"STATIC", L"0% (6500K Neutral)",
                WS_CHILD | WS_VISIBLE, 444, 268, 130, 22, hwnd, reinterpret_cast<HMENU>(ID_LBL_WARMTH), st->hInst, nullptr);
            HWND b_rst = CreateWindowExW(0, L"BUTTON", L"Reset", WS_CHILD | WS_VISIBLE,
                582, 264, 82, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_RESET_GAMMA), st->hInst, nullptr);

            HWND b_prj = CreateWindowExW(0, L"BUTTON", L"Multi-Monitor Projection...", WS_CHILD | WS_VISIBLE,
                14, 312, 195, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_PROJECT), st->hInst, nullptr);
            HWND b_dsk = CreateWindowExW(0, L"BUTTON", L"Classic Color / Screensaver (desk.cpl)", WS_CHILD | WS_VISIBLE,
                220, 312, 250, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_DESKCPL), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->cb_modes,      L"Choose a supported screen resolution and refresh rate (Hz) for the selected monitor.");
            add_tooltip(tip, hwnd, b_app,             L"Apply the selected resolution and refresh rate immediately.");
            add_tooltip(tip, hwnd, st->slider_warmth, L"Drag right to reduce harsh blue light at night (warmer orange tint). Drag to 0% for neutral colors.");
            add_tooltip(tip, hwnd, b_rst,             L"Restore neutral 6500K display colors immediately.");
            add_tooltip(tip, hwnd, b_prj,             L"Switch between PC screen only, Duplicate, Extend, or Second screen only.");
            add_tooltip(tip, hwnd, b_dsk,             L"Open classic Screen Saver & Display settings (desk.cpl).");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Select a monitor above to inspect or change display modes.",
                WS_CHILD | WS_VISIBLE, 14, 354, 650, 20, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            enumerate_monitors(st);
            if (!st->monitors.empty()) {
                ListView_SetItemState(st->lv_monitors, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
                populate_modes_for_selected(st);
            }
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_LV_MONITORS && nm->code == LVN_ITEMCHANGED) {
                populate_modes_for_selected(st);
            }
            return 0;
        }

        case WM_HSCROLL:
            if (reinterpret_cast<HWND>(lp) == st->slider_warmth) {
                int pos = static_cast<int>(SendMessageW(st->slider_warmth, TBM_GETPOS, 0, 0));
                int kelvin = 6500 - pos * 38;
                std::wstring txt = std::to_wstring(pos) + L"% (~" + std::to_wstring(kelvin) + L"K)";
                SetWindowTextW(st->lbl_warmth, txt.c_str());
                apply_gamma_warmth(pos);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_BTN_APPLY_MODE: {
                    int m_sel = ListView_GetNextItem(st->lv_monitors, -1, LVNI_SELECTED);
                    int c_sel = static_cast<int>(SendMessageW(st->cb_modes, CB_GETCURSEL, 0, 0));
                    if (m_sel >= 0 && static_cast<size_t>(m_sel) < st->monitors.size() &&
                        c_sel >= 0 && static_cast<size_t>(c_sel) < st->monitors[static_cast<size_t>(m_sel)].modes.size()) {
                        auto& mon = st->monitors[static_cast<size_t>(m_sel)];
                        DEVMODEW dm = mon.modes[static_cast<size_t>(c_sel)];
                        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_BITSPERPEL;
                        LONG rc = ChangeDisplaySettingsExW(mon.device_name.c_str(), &dm, nullptr, CDS_UPDATEREGISTRY, nullptr);
                        if (rc == DISP_CHANGE_SUCCESSFUL) {
                            SetWindowTextW(st->lbl_status, L"Display mode updated successfully.");
                            enumerate_monitors(st);
                        } else {
                            SetWindowTextW(st->lbl_status, (L"ChangeDisplaySettingsEx failed (code " + std::to_wstring(rc) + L").").c_str());
                        }
                    }
                    break;
                }
                case ID_BTN_RESET_GAMMA:
                    SendMessageW(st->slider_warmth, TBM_SETPOS, TRUE, 0);
                    SetWindowTextW(st->lbl_warmth, L"0% (6500K Neutral)");
                    apply_gamma_warmth(0);
                    break;
                case ID_BTN_PROJECT:
                    launch_sibling_exe(L"Win32Bridge.exe", L"--applet flyout-project");
                    break;
                case ID_BTN_DESKCPL:
                    launch_shell_command(L"control.exe desk.cpl,,1");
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

int run_applet_display(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = display_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_DisplayApplet";
    RegisterClassExW(&wc);

    DisplayState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Display, Refresh Rate & Night Light",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 694, 424, nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
