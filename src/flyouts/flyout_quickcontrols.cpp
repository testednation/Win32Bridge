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
    ID_QC_WIFI = 7105,
    ID_QC_PROJECT = 7106,
    ID_QC_CLIP = 7107,
    ID_QC_SOUND = 7108,
    ID_QC_SLEEP = 7109,
    ID_QC_CPL = 7110,
    ID_QC_CLOSE = 7111,
    ID_QC_CLIPBOARD = 7112,
    ID_QC_DESKTOPS = 7113,
    ID_QC_NIGHT_TILE = 7117,
    ID_QC_NOTIF_LIST = 7114,
    ID_QC_NOTIF_TEST = 7115,
    ID_QC_NOTIF_CLEAR = 7116,
};

constexpr int kQcW = 396;
constexpr int kQcH = 496;

// Interactive custom-painted regions inside the middle elevated card
constexpr RECT kCardSliders = {14, 174, 382, 314};
constexpr RECT kMuteBtnRect = {24, 187, 52, 217};
constexpr RECT kVolSliderRect = {56, 186, 370, 218};
constexpr RECT kBrightIconRect = {24, 229, 52, 259};
constexpr RECT kBrightSliderRect = {56, 228, 370, 260};
constexpr RECT kNightSwitchRect = {26, 280, 250, 306};

struct QcState {
    HINSTANCE hInst = nullptr;
    bool dark = false;
    HBRUSH bg_brush = nullptr;
    HWND lb_notifs = nullptr;
    HWND btn_night = nullptr;
    IAudioEndpointVolume* ep_vol = nullptr;

    int vol_pct = 65;
    bool muted = false;
    int bright_pct = 100;
    bool night_light = false;
    int drag_slider = 0; // 0=none, 1=volume, 2=brightness

    ~QcState() {
        if (ep_vol) ep_vol->Release();
        if (bg_brush) DeleteObject(bg_brush);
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
                     reinterpret_cast<LPARAM>(L"No recent notifications — click Test to send one"));
    } else {
        for (const auto& s : items) {
            SendMessageW(st->lb_notifs, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        }
    }
}

void set_monitor_brightness_pct(int pct) {
    pct = std::max(5, std::min(100, pct));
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
            float v = 0.65f;
            BOOL m = FALSE;
            st->ep_vol->GetMasterVolumeLevelScalar(&v);
            st->ep_vol->GetMute(&m);
            st->vol_pct = std::max(0, std::min(100, static_cast<int>(std::lround(v * 100.0f))));
            st->muted = (m != FALSE);
        }
        dev->Release();
    }
    en->Release();
}

// Crisp pure-GDI vector icons for Quick Settings tiles (zero missing-glyph boxes on any OS/Wine)
void draw_tile_vector_icon(HDC dc, int cx, int cy, int id, COLORREF col) {
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HBRUSH br = CreateSolidBrush(col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));

    switch (id) {
        case ID_QC_WIFI: {
            // 4 ascending Wi-Fi signal bars
            for (int i = 0; i < 4; ++i) {
                int bx = cx - 9 + i * 5;
                int bh = 4 + i * 3;
                RECT r = {bx, cy + 7 - bh, bx + 3, cy + 7};
                FillRect(dc, &r, br);
            }
            break;
        }
        case ID_QC_PROJECT: {
            // Dual displays icon
            Rectangle(dc, cx - 10, cy - 6, cx + 2, cy + 3);
            Rectangle(dc, cx - 2, cy - 2, cx + 10, cy + 7);
            break;
        }
        case ID_QC_CLIP: {
            // Dashed crop frame with corner brackets
            MoveToEx(dc, cx - 8, cy - 2, nullptr); LineTo(dc, cx - 8, cy - 7); LineTo(dc, cx - 3, cy - 7);
            MoveToEx(dc, cx + 3, cy - 7, nullptr); LineTo(dc, cx + 8, cy - 7); LineTo(dc, cx + 8, cy - 2);
            MoveToEx(dc, cx - 8, cy + 2, nullptr); LineTo(dc, cx - 8, cy + 7); LineTo(dc, cx - 3, cy + 7);
            MoveToEx(dc, cx + 3, cy + 7, nullptr); LineTo(dc, cx + 8, cy + 7); LineTo(dc, cx + 8, cy + 2);
            break;
        }
        case ID_QC_CLIPBOARD: {
            // Clipboard outline + top clip
            Rectangle(dc, cx - 6, cy - 5, cx + 7, cy + 8);
            RECT top = {cx - 3, cy - 8, cx + 4, cy - 3};
            FillRect(dc, &top, br);
            break;
        }
        case ID_QC_SOUND: {
            // Speaker + 2 wave lines
            POINT spk[6] = {{cx - 8, cy - 2}, {cx - 4, cy - 2}, {cx, cy - 6},
                            {cx, cy + 6}, {cx - 4, cy + 2}, {cx - 8, cy + 2}};
            SelectObject(dc, br);
            Polygon(dc, spk, 6);
            SelectObject(dc, GetStockObject(NULL_BRUSH));
            MoveToEx(dc, cx + 4, cy - 3, nullptr); LineTo(dc, cx + 4, cy + 4);
            MoveToEx(dc, cx + 8, cy - 6, nullptr); LineTo(dc, cx + 8, cy + 7);
            break;
        }
        case ID_QC_DESKTOPS: {
            // Two cascading desktop tiles
            Rectangle(dc, cx - 9, cy - 7, cx + 3, cy + 2);
            Rectangle(dc, cx - 3, cy - 2, cx + 9, cy + 7);
            break;
        }
        case ID_QC_NIGHT_TILE: {
            // Warm sun/moon disc with rays
            Ellipse(dc, cx - 5, cy - 5, cx + 6, cy + 6);
            MoveToEx(dc, cx, cy - 9, nullptr); LineTo(dc, cx, cy - 7);
            MoveToEx(dc, cx, cy + 8, nullptr); LineTo(dc, cx, cy + 10);
            MoveToEx(dc, cx - 9, cy, nullptr); LineTo(dc, cx - 7, cy);
            MoveToEx(dc, cx + 8, cy, nullptr); LineTo(dc, cx + 10, cy);
            break;
        }
        case ID_QC_CPL: {
            // 3 horizontal sliders icon
            for (int row = -1; row <= 1; ++row) {
                int y = cy + row * 5;
                MoveToEx(dc, cx - 9, y, nullptr); LineTo(dc, cx + 9, y);
                int kx = cx + (row == 0 ? 3 : -3);
                RECT kn = {kx - 2, y - 2, kx + 3, y + 3};
                FillRect(dc, &kn, br);
            }
            break;
        }
    }

    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    DeleteObject(br);
}

void draw_speaker_icon(HDC dc, RECT r, bool muted, COLORREF col, COLORREF accent) {
    int cx = (r.left + r.right) / 2;
    int cy = (r.top + r.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, 2, muted ? RGB(208, 46, 52) : col);
    HBRUSH br = CreateSolidBrush(muted ? RGB(208, 46, 52) : col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, br);

    POINT spk[6] = {{cx - 7, cy - 2}, {cx - 3, cy - 2}, {cx + 1, cy - 6},
                    {cx + 1, cy + 6}, {cx - 3, cy + 2}, {cx - 7, cy + 2}};
    Polygon(dc, spk, 6);

    if (muted) {
        MoveToEx(dc, cx + 4, cy - 4, nullptr); LineTo(dc, cx + 10, cy + 4);
        MoveToEx(dc, cx + 10, cy - 4, nullptr); LineTo(dc, cx + 4, cy + 4);
    } else {
        HPEN ap = CreatePen(PS_SOLID, 2, accent);
        SelectObject(dc, ap);
        MoveToEx(dc, cx + 5, cy - 3, nullptr); LineTo(dc, cx + 5, cy + 4);
        MoveToEx(dc, cx + 9, cy - 6, nullptr); LineTo(dc, cx + 9, cy + 7);
        SelectObject(dc, pen);
        DeleteObject(ap);
    }

    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    DeleteObject(br);
}

void draw_sun_icon(HDC dc, RECT r, COLORREF col) {
    int cx = (r.left + r.right) / 2;
    int cy = (r.top + r.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - 4, cy - 4, cx + 5, cy + 5);
    MoveToEx(dc, cx, cy - 8, nullptr); LineTo(dc, cx, cy - 6);
    MoveToEx(dc, cx, cy + 7, nullptr); LineTo(dc, cx, cy + 9);
    MoveToEx(dc, cx - 8, cy, nullptr); LineTo(dc, cx - 6, cy);
    MoveToEx(dc, cx + 7, cy, nullptr); LineTo(dc, cx + 9, cy);
    MoveToEx(dc, cx - 6, cy - 6, nullptr); LineTo(dc, cx - 4, cy - 4);
    MoveToEx(dc, cx + 5, cy + 5, nullptr); LineTo(dc, cx + 7, cy + 7);
    MoveToEx(dc, cx + 6, cy - 6, nullptr); LineTo(dc, cx + 4, cy - 4);
    MoveToEx(dc, cx - 5, cy + 5, nullptr); LineTo(dc, cx - 7, cy + 7);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

int slider_value_from_x(RECT sr, int x, int min_v, int max_v) {
    // Matches draw_fluent_slider geometry: label=74+2, track_l=tx+8, val_w=40, track_r=r.right-40-8
    int track_l = sr.left + 76 + 8;
    int track_r = sr.right - 40 - 8;
    if (track_r <= track_l) return min_v;
    double frac = static_cast<double>(x - track_l) / static_cast<double>(track_r - track_l);
    frac = std::max(0.0, std::min(1.0, frac));
    return min_v + static_cast<int>(std::lround(frac * (max_v - min_v)));
}

void update_slider_from_mouse(QcState* st, HWND hwnd, int x) {
    if (st->drag_slider == 1) {
        int v = slider_value_from_x(kVolSliderRect, x, 0, 100);
        if (v != st->vol_pct || st->muted) {
            st->vol_pct = v;
            st->muted = (v == 0);
            if (st->ep_vol) {
                st->ep_vol->SetMasterVolumeLevelScalar(v / 100.0f, nullptr);
                st->ep_vol->SetMute(st->muted ? TRUE : FALSE, nullptr);
            }
            InvalidateRect(hwnd, &kCardSliders, FALSE);
        }
    } else if (st->drag_slider == 2) {
        int b = slider_value_from_x(kBrightSliderRect, x, 10, 100);
        if (b != st->bright_pct) {
            st->bright_pct = b;
            set_monitor_brightness_pct(b);
            InvalidateRect(hwnd, &kCardSliders, FALSE);
        }
    }
}

LRESULT CALLBACK qc_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<QcState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<QcState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);
            FluentPalette pal = get_fluent_palette(st->dark);
            st->bg_brush = CreateSolidBrush(pal.bg);

            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kQcW - 44, 10, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_QC_CLOSE), st->hInst, nullptr);

            // 4x2 WinUI 3 Quick Settings Toggle Tiles (86x54 each)
            const int tile_w = 86, tile_h = 54, gap = 8;
            const int x0 = 14, y0 = 48;
            HWND q1 = CreateWindowExW(0, L"BUTTON", L"Wi-Fi",         WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 0 * (tile_w + gap), y0, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_WIFI), st->hInst, nullptr);
            HWND q2 = CreateWindowExW(0, L"BUTTON", L"Project",       WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 1 * (tile_w + gap), y0, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_PROJECT), st->hInst, nullptr);
            HWND q3 = CreateWindowExW(0, L"BUTTON", L"ScreenClip",    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 2 * (tile_w + gap), y0, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_CLIP), st->hInst, nullptr);
            HWND q4 = CreateWindowExW(0, L"BUTTON", L"Clipboard",     WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 3 * (tile_w + gap), y0, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_CLIPBOARD), st->hInst, nullptr);

            HWND q5 = CreateWindowExW(0, L"BUTTON", L"Sound",         WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 0 * (tile_w + gap), y0 + tile_h + gap, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_SOUND), st->hInst, nullptr);
            HWND q6 = CreateWindowExW(0, L"BUTTON", L"Desktops",      WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 1 * (tile_w + gap), y0 + tile_h + gap, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_DESKTOPS), st->hInst, nullptr);
            st->btn_night = CreateWindowExW(0, L"BUTTON", L"Night Light", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 2 * (tile_w + gap), y0 + tile_h + gap, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_NIGHT_TILE), st->hInst, nullptr);
            HWND q8 = CreateWindowExW(0, L"BUTTON", L"Control Panel", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, x0 + 3 * (tile_w + gap), y0 + tile_h + gap, tile_w, tile_h, hwnd, reinterpret_cast<HMENU>(ID_QC_CPL), st->hInst, nullptr);

            // Sleep PC compact Fluent button inside bottom-right of sliders card
            HWND b_sleep = CreateWindowExW(0, L"BUTTON", L"Sleep PC",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                282, 279, 86, 26, hwnd, reinterpret_cast<HMENU>(ID_QC_SLEEP), st->hInst, nullptr);

            // Notifications section actions
            HWND b_ntest = CreateWindowExW(0, L"BUTTON", L"Test",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                268, 323, 52, 24, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_TEST), st->hInst, nullptr);
            HWND b_nclr = CreateWindowExW(0, L"BUTTON", L"Clear",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                326, 323, 56, 24, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_CLEAR), st->hInst, nullptr);

            st->lb_notifs = CreateWindowExW(0, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                14, 354, kQcW - 28, 128, hwnd, reinterpret_cast<HMENU>(ID_QC_NOTIF_LIST), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_close, L"Close Quick Settings (Esc).");
            add_tooltip(tip, hwnd, q1, L"Open Available Wi-Fi Networks flyout.");
            add_tooltip(tip, hwnd, q2, L"Switch between PC screen, Duplicate, Extend, or Second screen.");
            add_tooltip(tip, hwnd, q3, L"Capture and annotate a region of your screen.");
            add_tooltip(tip, hwnd, q4, L"Open Win32 Clipboard History (Ctrl+Alt+V).");
            add_tooltip(tip, hwnd, q5, L"Open the Per-App Volume Mixer & VU Meter (WASAPI).");
            add_tooltip(tip, hwnd, q6, L"Open Virtual Desktops & Window Switcher (Ctrl+Alt+T).");
            add_tooltip(tip, hwnd, st->btn_night, L"Toggle warm Night Light color filter to reduce eye strain.");
            add_tooltip(tip, hwnd, q8, L"Open the classic Windows Control Panel.");
            add_tooltip(tip, hwnd, b_sleep, L"Put this computer to sleep immediately.");
            add_tooltip(tip, hwnd, b_ntest, L"Log a sample notification entry to the Action Center feed.");
            add_tooltip(tip, hwnd, b_nclr,  L"Clear all saved entries from the notification feed.");

            init_volume(st);
            reload_notifications(st);
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlID == ID_QC_NOTIF_LIST) {
                mis->itemHeight = 40;
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            FluentPalette pal = get_fluent_palette(st->dark);

            if (dis->CtlID == ID_QC_NOTIF_LIST) {
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH bg = CreateSolidBrush(pal.bg);
                FillRect(dc, &r, bg);
                DeleteObject(bg);

                if (dis->itemID == static_cast<UINT>(-1)) return TRUE;
                wchar_t buf[512] = {};
                SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, reinterpret_cast<LPARAM>(buf));

                RECT card = {r.left + 1, r.top + 2, r.right - 2, r.bottom - 2};
                draw_fluent_card(dc, card, pal, 8, false);

                // Cobalt Blue left indicator pill
                HBRUSH abr = CreateSolidBrush(pal.accent);
                HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
                HGDIOBJ ob = SelectObject(dc, abr);
                HGDIOBJ op = SelectObject(dc, ap);
                RoundRect(dc, card.left + 5, card.top + 8, card.left + 8, card.bottom - 8, 3, 3);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(abr);
                DeleteObject(ap);

                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, pal.text);
                HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_NORMAL));
                RECT tr = {card.left + 16, card.top + 4, card.right - 10, card.bottom - 4};
                DrawTextW(dc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }

            UINT id = dis->CtlID;
            if (id == ID_QC_CLOSE || id == ID_QC_NOTIF_TEST || id == ID_QC_NOTIF_CLEAR) {
                draw_fluent_button(dis, FluentBtnStyle::Subtle, st->dark);
                return TRUE;
            }
            if (id == ID_QC_SLEEP) {
                // Clear corners to card fill since Sleep sits inside the elevated card
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH cbr = CreateSolidBrush(pal.card);
                FillRect(dc, &r, cbr);
                DeleteObject(cbr);
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                HBRUSH fbr = CreateSolidBrush(pressed ? pal.card_pressed : pal.card_hover);
                HPEN fp = CreatePen(PS_SOLID, 1, pal.border);
                HGDIOBJ ob = SelectObject(dc, fbr);
                HGDIOBJ op = SelectObject(dc, fp);
                RoundRect(dc, r.left, r.top, r.right, r.bottom, 8, 8);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(fbr);
                DeleteObject(fp);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, pal.text);
                HGDIOBJ of = SelectObject(dc, get_fluent_font(11, FW_SEMIBOLD));
                DrawTextW(dc, L"Sleep PC", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }

            // Quick Settings ToggleTile with pure-GDI vector icon!
            bool active = (id == ID_QC_NIGHT_TILE && st->night_light) || (id == ID_QC_WIFI);
            // Draw tile background + label via draw_fluent_button with blank glyph space, then stamp crisp vector icon!
            draw_fluent_button(dis, FluentBtnStyle::ToggleTile, st->dark, active, L" ");
            int cx = (dis->rcItem.left + dis->rcItem.right) / 2;
            int cy = dis->rcItem.top + 18 + ((dis->itemState & ODS_SELECTED) ? 1 : 0);
            COLORREF icol = active ? pal.accent_text : pal.text;
            draw_tile_vector_icon(dis->hDC, cx, cy, static_cast<int>(id), icol);
            return TRUE;
        }

        case WM_CTLCOLORLISTBOX: {
            if (st && st->bg_brush) {
                HDC dc = reinterpret_cast<HDC>(wp);
                FluentPalette pal = get_fluent_palette(st->dark);
                SetBkColor(dc, pal.bg);
                return reinterpret_cast<LRESULT>(st->bg_brush);
            }
            break;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            FluentPalette pal = get_fluent_palette(st ? st->dark : false);

            draw_fluent_flyout_bg(dc, hwnd, pal);

            // Header title + Cobalt Blue accent pill
            HBRUSH abr = CreateSolidBrush(pal.accent);
            HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
            HGDIOBJ ob = SelectObject(dc, abr);
            HGDIOBJ op = SelectObject(dc, ap);
            RoundRect(dc, 16, 17, 21, 33, 4, 4);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(abr);
            DeleteObject(ap);

            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, pal.text);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(16, FW_SEMIBOLD));
            RECT htr = {28, 12, kQcW - 50, 38};
            DrawTextW(dc, L"Quick Settings", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            // Elevated Sliders & Night Light Card
            draw_fluent_card(dc, kCardSliders, pal, 12, false);

            // Volume row
            draw_speaker_icon(dc, kMuteBtnRect, st->muted, pal.text, pal.accent);
            std::wstring vol_txt = st->muted ? L"Mute" : (std::to_wstring(st->vol_pct) + L"%");
            draw_fluent_slider(dc, kVolSliderRect, st->muted ? 0 : st->vol_pct, 0, 100,
                               st->dark, nullptr, L"Volume", vol_txt.c_str());

            // Brightness row
            draw_sun_icon(dc, kBrightIconRect, pal.text);
            std::wstring br_txt = std::to_wstring(st->bright_pct) + L"%";
            draw_fluent_slider(dc, kBrightSliderRect, st->bright_pct, 10, 100,
                               st->dark, nullptr, L"Brightness", br_txt.c_str());

            // Subtle divider inside card
            HPEN dpen = CreatePen(PS_SOLID, 1, pal.border);
            HGDIOBJ odp = SelectObject(dc, dpen);
            MoveToEx(dc, kCardSliders.left + 12, 271, nullptr);
            LineTo(dc, kCardSliders.right - 12, 271);
            SelectObject(dc, odp);
            DeleteObject(dpen);

            // WinUI 3 Pill ToggleSwitch for Night Light
            draw_fluent_toggle_switch(dc, kNightSwitchRect, st->night_light, st->dark, L"Night Light (Warm)");

            // Notifications section heading
            SetTextColor(dc, pal.text);
            SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
            RECT ntr = {16, 324, 240, 348};
            DrawTextW(dc, L"Notifications", -1, &ntr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SelectObject(dc, of);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            if (!st) break;
            POINT pt = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            if (PtInRect(&kMuteBtnRect, pt)) {
                st->muted = !st->muted;
                if (st->ep_vol) st->ep_vol->SetMute(st->muted ? TRUE : FALSE, nullptr);
                InvalidateRect(hwnd, &kCardSliders, FALSE);
                return 0;
            }
            if (PtInRect(&kVolSliderRect, pt)) {
                st->drag_slider = 1;
                SetCapture(hwnd);
                update_slider_from_mouse(st, hwnd, pt.x);
                return 0;
            }
            if (PtInRect(&kBrightSliderRect, pt)) {
                st->drag_slider = 2;
                SetCapture(hwnd);
                update_slider_from_mouse(st, hwnd, pt.x);
                return 0;
            }
            if (PtInRect(&kNightSwitchRect, pt)) {
                st->night_light = !st->night_light;
                set_night_light(st->night_light);
                InvalidateRect(hwnd, &kCardSliders, FALSE);
                if (st->btn_night) InvalidateRect(st->btn_night, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (st && st->drag_slider != 0) {
                update_slider_from_mouse(st, hwnd, static_cast<short>(LOWORD(lp)));
                return 0;
            }
            break;
        }

        case WM_LBUTTONUP: {
            if (st && st->drag_slider != 0) {
                st->drag_slider = 0;
                ReleaseCapture();
                return 0;
            }
            break;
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
                case ID_QC_NIGHT_TILE:
                    st->night_light = !st->night_light;
                    set_night_light(st->night_light);
                    InvalidateRect(hwnd, &kCardSliders, FALSE);
                    if (st->btn_night) InvalidateRect(st->btn_night, nullptr, FALSE);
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
                    append_notification_log(L"Win32Bridge", L"WinUI 3 Quick Settings is active.");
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
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_QuickControls";
    RegisterClassExW(&wc);

    QcState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Quick Settings",
        WS_POPUP,
        0, 0, kQcW, kQcH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    position_bottom_right_flyout(hwnd, kQcW, kQcH);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
