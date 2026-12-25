#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Self-contained DisplayConfig structs for HDR & Per-Monitor DPI Scale (loaded dynamically -> zero Vista+ imports)
struct W32B_DisplayConfigHdr {
    INT32 type;
    UINT32 size;
    LUID adapterId;
    UINT32 id;
};

struct W32B_GetAdvColorInfo {
    W32B_DisplayConfigHdr header; // type = 9
    UINT32 value;                 // bit0 = supported, bit1 = enabled
    UINT32 colorEncoding;
    UINT32 bitsPerColorChannel;
};

struct W32B_SetAdvColorState {
    W32B_DisplayConfigHdr header; // type = 10
    UINT32 enableAdvancedColor;   // bit0 = enable
};

struct W32B_DpiScaleGet {
    W32B_DisplayConfigHdr header; // type = -3
    INT32 minScaleRel;
    INT32 curScaleRel;
    INT32 maxScaleRel;
};

struct W32B_DpiScaleSet {
    W32B_DisplayConfigHdr header; // type = -4
    INT32 scaleRel;
};

using GetDispBufSizesFn = LONG(WINAPI*)(UINT32, UINT32*, UINT32*);
using QueryDispCfgFn    = LONG(WINAPI*)(UINT32, UINT32*, DISPLAYCONFIG_PATH_INFO*, UINT32*, DISPLAYCONFIG_MODE_INFO*, void*);
using DispGetInfoFn     = LONG(WINAPI*)(W32B_DisplayConfigHdr*);
using DispSetInfoFn     = LONG(WINAPI*)(W32B_DisplayConfigHdr*);

struct DispCfgApi {
    GetDispBufSizesFn get_sizes = nullptr;
    QueryDispCfgFn query = nullptr;
    DispGetInfoFn get_info = nullptr;
    DispSetInfoFn set_info = nullptr;

    bool load() {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        if (!u32) return false;
        get_sizes = reinterpret_cast<GetDispBufSizesFn>(GetProcAddress(u32, "GetDisplayConfigBufferSizes"));
        query     = reinterpret_cast<QueryDispCfgFn>(GetProcAddress(u32, "QueryDisplayConfig"));
        get_info  = reinterpret_cast<DispGetInfoFn>(GetProcAddress(u32, "DisplayConfigGetDeviceInfo"));
        set_info  = reinterpret_cast<DispSetInfoFn>(GetProcAddress(u32, "DisplayConfigSetDeviceInfo"));
        return get_sizes && query && get_info && set_info;
    }
};

static const int kDpiLevels[] = {100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500};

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
    ID_CHK_HDR = 3010,
    ID_CB_DPI = 3011,
    ID_BTN_APPLY_DPI = 3012,
};

struct MonitorEntry {
    std::wstring device_name;
    std::wstring friendly_name;
    DEVMODEW current_mode = {};
    std::vector<DEVMODEW> modes;
    bool has_cfg_path = false;
    LUID adapter_id = {};
    UINT32 source_id = 0;
    UINT32 target_id = 0;
    bool hdr_supported = false;
    bool hdr_enabled = false;
    int dpi_min_rel = 0;
    int dpi_cur_rel = 0;
    int dpi_max_rel = 0;
    bool dpi_valid = false;
};

struct DisplayState {
    HINSTANCE hInst = nullptr;
    HWND lv_monitors = nullptr;
    HWND cb_modes = nullptr;
    HWND chk_hdr = nullptr;
    HWND cb_dpi = nullptr;
    HWND slider_warmth = nullptr;
    HWND lbl_warmth = nullptr;
    HWND lbl_status = nullptr;
    DispCfgApi dcfg;
    bool dcfg_ok = false;
    std::vector<MonitorEntry> monitors;
};

bool apply_gamma_warmth(int warmth_pct) {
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

void attach_displayconfig_info(DisplayState* st) {
    if (!st->dcfg_ok) return;
    UINT32 path_cnt = 0, mode_cnt = 0;
    if (st->dcfg.get_sizes(QDC_ONLY_ACTIVE_PATHS, &path_cnt, &mode_cnt) != ERROR_SUCCESS || path_cnt == 0)
        return;

    std::vector<DISPLAYCONFIG_PATH_INFO> paths(path_cnt);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(mode_cnt);
    if (st->dcfg.query(QDC_ONLY_ACTIVE_PATHS, &path_cnt, paths.data(), &mode_cnt, modes.data(), nullptr) != ERROR_SUCCESS)
        return;

    for (UINT32 i = 0; i < path_cnt; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME sname = {};
        sname.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        sname.header.size = sizeof(sname);
        sname.header.adapterId = paths[i].sourceInfo.adapterId;
        sname.header.id = paths[i].sourceInfo.id;
        if (st->dcfg.get_info(reinterpret_cast<W32B_DisplayConfigHdr*>(&sname)) != ERROR_SUCCESS)
            continue;

        for (auto& mon : st->monitors) {
            if (mon.device_name == sname.viewGdiDeviceName) {
                mon.has_cfg_path = true;
                mon.adapter_id = paths[i].targetInfo.adapterId;
                mon.source_id = paths[i].sourceInfo.id;
                mon.target_id = paths[i].targetInfo.id;

                W32B_GetAdvColorInfo hdr = {};
                hdr.header.type = 9;
                hdr.header.size = sizeof(hdr);
                hdr.header.adapterId = mon.adapter_id;
                hdr.header.id = mon.target_id;
                if (st->dcfg.get_info(&hdr.header) == ERROR_SUCCESS) {
                    mon.hdr_supported = (hdr.value & 1u) != 0;
                    mon.hdr_enabled   = (hdr.value & 2u) != 0;
                }

                W32B_DpiScaleGet dpi = {};
                dpi.header.type = -3;
                dpi.header.size = sizeof(dpi);
                dpi.header.adapterId = paths[i].sourceInfo.adapterId;
                dpi.header.id = mon.source_id;
                if (st->dcfg.get_info(&dpi.header) == ERROR_SUCCESS) {
                    mon.dpi_min_rel = dpi.minScaleRel;
                    mon.dpi_cur_rel = dpi.curScaleRel;
                    mon.dpi_max_rel = dpi.maxScaleRel;
                    mon.dpi_valid = true;
                }
            }
        }
    }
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

        st->monitors.push_back(me);
    }

    attach_displayconfig_info(st);

    for (size_t idx = 0; idx < st->monitors.size(); ++idx) {
        const auto& me = st->monitors[idx];
        std::wstring res = std::to_wstring(me.current_mode.dmPelsWidth) + L" x " +
                           std::to_wstring(me.current_mode.dmPelsHeight);
        std::wstring hz = std::to_wstring(me.current_mode.dmDisplayFrequency) + L" Hz";
        std::wstring hdr = me.hdr_supported ? (me.hdr_enabled ? L"HDR On" : L"HDR Off") : L"SDR";
        lv_add_row(st->lv_monitors, {me.device_name, me.friendly_name, res, hz, hdr}, static_cast<LPARAM>(idx));
    }
}

void populate_modes_for_selected(DisplayState* st) {
    SendMessageW(st->cb_modes, CB_RESETCONTENT, 0, 0);
    SendMessageW(st->cb_dpi, CB_RESETCONTENT, 0, 0);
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

    // Sync HDR checkbox
    EnableWindow(st->chk_hdr, mon.hdr_supported ? TRUE : FALSE);
    SendMessageW(st->chk_hdr, BM_SETCHECK, mon.hdr_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(st->chk_hdr, mon.hdr_supported ? L"Enable HDR (High Dynamic Range)"
                                                  : L"Enable HDR (Not Supported on Monitor)");

    // Sync Per-Monitor DPI Scale combo
    if (mon.dpi_valid) {
        int rec_idx = -mon.dpi_min_rel;
        int cur_sel = 0;
        for (int rel = mon.dpi_min_rel; rel <= mon.dpi_max_rel; ++rel) {
            int abs_idx = rec_idx + rel;
            if (abs_idx < 0 || abs_idx >= static_cast<int>(sizeof(kDpiLevels) / sizeof(kDpiLevels[0]))) continue;
            std::wstring lbl = std::to_wstring(kDpiLevels[abs_idx]) + L"%";
            if (rel == 0) lbl += L" (Recommended)";
            int pos = static_cast<int>(SendMessageW(st->cb_dpi, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl.c_str())));
            SendMessageW(st->cb_dpi, CB_SETITEMDATA, pos, static_cast<LPARAM>(rel));
            if (rel == mon.dpi_cur_rel) cur_sel = pos;
        }
        SendMessageW(st->cb_dpi, CB_SETCURSEL, cur_sel, 0);
        EnableWindow(st->cb_dpi, TRUE);
    } else {
        SendMessageW(st->cb_dpi, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"100% (OS Default)"));
        SendMessageW(st->cb_dpi, CB_SETCURSEL, 0, 0);
        EnableWindow(st->cb_dpi, FALSE);
    }
}

LRESULT CALLBACK display_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DisplayState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DisplayState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->dcfg_ok = st->dcfg.load();

            CreateWindowExW(0, L"STATIC", L"Attached Displays (Win32 DisplayConfig / HDR / Per-Monitor DPI):",
                WS_CHILD | WS_VISIBLE, 14, 12, 540, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv_monitors = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 36, 650, 140, hwnd, reinterpret_cast<HMENU>(ID_LV_MONITORS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_monitors, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_monitors, 0, L"Device", 110);
            lv_add_column(st->lv_monitors, 1, L"Monitor / Adapter", 230);
            lv_add_column(st->lv_monitors, 2, L"Resolution", 115);
            lv_add_column(st->lv_monitors, 3, L"Refresh", 85);
            lv_add_column(st->lv_monitors, 4, L"Color / HDR", 90);

            CreateWindowExW(0, L"STATIC", L"Resolution && Refresh Rate:", WS_CHILD | WS_VISIBLE, 14, 190, 160, 22, hwnd, nullptr, st->hInst, nullptr);
            st->cb_modes = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                180, 186, 310, 220, hwnd, reinterpret_cast<HMENU>(ID_CB_MODES), st->hInst, nullptr);
            HWND b_app = CreateWindowExW(0, L"BUTTON", L"Apply Mode", WS_CHILD | WS_VISIBLE,
                502, 185, 162, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_APPLY_MODE), st->hInst, nullptr);

            // Per-Monitor DPI Scale & HDR row
            CreateWindowExW(0, L"STATIC", L"DPI Scaling:", WS_CHILD | WS_VISIBLE, 14, 226, 80, 22, hwnd, nullptr, st->hInst, nullptr);
            st->cb_dpi = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                100, 222, 160, 200, hwnd, reinterpret_cast<HMENU>(ID_CB_DPI), st->hInst, nullptr);
            HWND b_dpi = CreateWindowExW(0, L"BUTTON", L"Apply DPI", WS_CHILD | WS_VISIBLE,
                268, 221, 90, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_APPLY_DPI), st->hInst, nullptr);
            st->chk_hdr = CreateWindowExW(0, L"BUTTON", L"Enable HDR (High Dynamic Range)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 376, 224, 288, 22,
                hwnd, reinterpret_cast<HMENU>(ID_CHK_HDR), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Night Light / Color Warmth (GDI Gamma Ramp):",
                WS_CHILD | WS_VISIBLE, 14, 264, 340, 20, hwnd, nullptr, st->hInst, nullptr);
            st->slider_warmth = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS,
                14, 288, 420, 30, hwnd, reinterpret_cast<HMENU>(ID_SLIDER_WARMTH), st->hInst, nullptr);
            SendMessageW(st->slider_warmth, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->slider_warmth, TBM_SETTICFREQ, 10, 0);

            st->lbl_warmth = CreateWindowExW(0, L"STATIC", L"0% (6500K Neutral)",
                WS_CHILD | WS_VISIBLE, 444, 292, 130, 22, hwnd, reinterpret_cast<HMENU>(ID_LBL_WARMTH), st->hInst, nullptr);
            HWND b_rst = CreateWindowExW(0, L"BUTTON", L"Reset", WS_CHILD | WS_VISIBLE,
                582, 288, 82, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_RESET_GAMMA), st->hInst, nullptr);

            HWND b_prj = CreateWindowExW(0, L"BUTTON", L"Multi-Monitor Projection...", WS_CHILD | WS_VISIBLE,
                14, 336, 195, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_PROJECT), st->hInst, nullptr);
            HWND b_dsk = CreateWindowExW(0, L"BUTTON", L"Classic Color / Screensaver (desk.cpl)", WS_CHILD | WS_VISIBLE,
                220, 336, 250, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_DESKCPL), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->cb_modes,      L"Choose a supported screen resolution and refresh rate (Hz) for the selected monitor.");
            add_tooltip(tip, hwnd, b_app,             L"Apply the selected resolution and refresh rate immediately.");
            add_tooltip(tip, hwnd, st->cb_dpi,        L"Change text & app scaling (100%-300%) for the selected monitor on Windows 10/11.");
            add_tooltip(tip, hwnd, b_dpi,             L"Apply the selected per-monitor DPI scaling immediately.");
            add_tooltip(tip, hwnd, st->chk_hdr,       L"Toggle Windows HDR / Advanced Color on HDR-capable monitors.");
            add_tooltip(tip, hwnd, st->slider_warmth, L"Drag right to reduce harsh blue light at night (warmer orange tint). Drag to 0% for neutral colors.");
            add_tooltip(tip, hwnd, b_rst,             L"Restore neutral 6500K display colors immediately.");
            add_tooltip(tip, hwnd, b_prj,             L"Switch between PC screen only, Duplicate, Extend, or Second screen only.");
            add_tooltip(tip, hwnd, b_dsk,             L"Open classic Screen Saver & Display settings (desk.cpl).");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Select a monitor above to inspect or change display modes, DPI scale, or HDR.",
                WS_CHILD | WS_VISIBLE, 14, 378, 650, 20, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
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
                case ID_BTN_APPLY_DPI: {
                    int m_sel = ListView_GetNextItem(st->lv_monitors, -1, LVNI_SELECTED);
                    int d_sel = static_cast<int>(SendMessageW(st->cb_dpi, CB_GETCURSEL, 0, 0));
                    if (st->dcfg_ok && m_sel >= 0 && static_cast<size_t>(m_sel) < st->monitors.size() && d_sel >= 0) {
                        auto& mon = st->monitors[static_cast<size_t>(m_sel)];
                        if (mon.dpi_valid) {
                            W32B_DpiScaleSet req = {};
                            req.header.type = -4;
                            req.header.size = sizeof(req);
                            req.header.adapterId = mon.adapter_id;
                            req.header.id = mon.source_id;
                            req.scaleRel = static_cast<INT32>(SendMessageW(st->cb_dpi, CB_GETITEMDATA, d_sel, 0));
                            LONG rc = st->dcfg.set_info(&req.header);
                            SetWindowTextW(st->lbl_status,
                                rc == ERROR_SUCCESS ? L"Per-monitor DPI scale applied."
                                                    : (L"DisplayConfig DPI scale failed (code " + std::to_wstring(rc) + L").").c_str());
                        }
                    }
                    break;
                }
                case ID_CHK_HDR: {
                    int m_sel = ListView_GetNextItem(st->lv_monitors, -1, LVNI_SELECTED);
                    if (st->dcfg_ok && m_sel >= 0 && static_cast<size_t>(m_sel) < st->monitors.size()) {
                        auto& mon = st->monitors[static_cast<size_t>(m_sel)];
                        if (mon.hdr_supported) {
                            bool enable = (SendMessageW(st->chk_hdr, BM_GETCHECK, 0, 0) == BST_CHECKED);
                            W32B_SetAdvColorState req = {};
                            req.header.type = 10;
                            req.header.size = sizeof(req);
                            req.header.adapterId = mon.adapter_id;
                            req.header.id = mon.target_id;
                            req.enableAdvancedColor = enable ? 1u : 0u;
                            LONG rc = st->dcfg.set_info(&req.header);
                            SetWindowTextW(st->lbl_status,
                                rc == ERROR_SUCCESS ? (enable ? L"HDR enabled on selected monitor." : L"HDR disabled on selected monitor.")
                                                    : (L"HDR toggle failed (code " + std::to_wstring(rc) + L").").c_str());
                            enumerate_monitors(st);
                        }
                    }
                    break;
                }
                case ID_BTN_RESET_GAMMA:
                    SendMessageW(st->slider_warmth, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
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
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_DisplayApplet";
    RegisterClassExW(&wc);

    DisplayState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Display, HDR, DPI Scale & Night Light",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 694, 448, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Display, HDR, DPI & Night Light",
        L"Configure resolution, refresh rate, per-monitor DPI scaling, HDR & warm color gamma",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
