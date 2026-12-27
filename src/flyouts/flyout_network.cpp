#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/wifi_xml.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <wlanapi.h>
#ifndef WLAN_AVAILABLE_NETWORK_CONNECTED
#define WLAN_AVAILABLE_NETWORK_CONNECTED 0x00000001
#endif
#ifndef WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES
#define WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES 0x00000001
#endif
#ifndef WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_MANUAL_HIDDEN_PROFILES
#define WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_MANUAL_HIDDEN_PROFILES 0x00000002
#endif
#include <algorithm>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum NetFlyoutCtrl {
    ID_NF_LIST = 7001,
    ID_NF_CONNECT = 7002,
    ID_NF_DISCONNECT = 7003,
    ID_NF_SETTINGS = 7004,
    ID_NF_CLOSE = 7005,
    ID_NF_SCAN = 7006,
};

constexpr int kNfW = 372;
constexpr int kNfH = 446;
constexpr UINT_PTR kTimerFlyoutScan = 701;

struct FlyoutNet {
    GUID guid = {};
    bool has_guid = false;
    std::wstring ssid;
    std::wstring profile;
    DWORD signal = 0;
    bool connected = false;
    bool secured = false;
    bool wpa3 = false;
    bool saved_only = false;
};

struct NetFlyoutState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND list = nullptr;
    HMODULE wlan_mod = nullptr;
    HBRUSH bg_brush = nullptr;
    bool dark = false;
    bool in_modal_dialog = false;
    DWORD last_err = ERROR_SUCCESS;
    std::vector<FlyoutNet> nets;

    ~NetFlyoutState() {
        if (wlan_mod) FreeLibrary(wlan_mod);
        if (bg_brush) DeleteObject(bg_brush);
    }
};

void merge_flyout_net(std::vector<FlyoutNet>& list, const FlyoutNet& cand) {
    if (cand.ssid.empty()) return;
    for (auto& ex : list) {
        if (ex.ssid == cand.ssid) {
            if (cand.signal > ex.signal) ex.signal = cand.signal;
            if (cand.connected) ex.connected = true;
            if (ex.profile.empty() && !cand.profile.empty()) ex.profile = cand.profile;
            if (!cand.saved_only) ex.saved_only = false;
            if (!ex.has_guid && cand.has_guid) { ex.guid = cand.guid; ex.has_guid = true; }
            return;
        }
    }
    list.push_back(cand);
}

void load_networks(NetFlyoutState* st, bool trigger_scan) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->nets.clear();

    DWORD last_err = ERROR_SUCCESS;
    GUID first_guid = {};
    bool have_guid = false;

    if (!st->wlan_mod) st->wlan_mod = LoadLibraryW(L"wlanapi.dll");
    if (st->wlan_mod) {
        auto pOpen  = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(st->wlan_mod, "WlanOpenHandle"));
        auto pClose = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(st->wlan_mod, "WlanCloseHandle"));
        auto pEnum  = reinterpret_cast<decltype(&WlanEnumInterfaces)>(GetProcAddress(st->wlan_mod, "WlanEnumInterfaces"));
        auto pScan  = reinterpret_cast<decltype(&WlanScan)>(GetProcAddress(st->wlan_mod, "WlanScan"));
        auto pList  = reinterpret_cast<decltype(&WlanGetAvailableNetworkList)>(GetProcAddress(st->wlan_mod, "WlanGetAvailableNetworkList"));
        auto pProfs = reinterpret_cast<decltype(&WlanGetProfileList)>(GetProcAddress(st->wlan_mod, "WlanGetProfileList"));
        auto pFree  = reinterpret_cast<decltype(&WlanFreeMemory)>(GetProcAddress(st->wlan_mod, "WlanFreeMemory"));

        if (pOpen && pClose && pEnum && pList && pFree) {
            DWORD ver = 0;
            HANDLE client = nullptr;
            DWORD orc = pOpen(2, nullptr, &ver, &client);
            if (orc != ERROR_SUCCESS) orc = pOpen(1, nullptr, &ver, &client);
            if (orc == ERROR_SUCCESS && client) {
                PWLAN_INTERFACE_INFO_LIST ifs = nullptr;
                if (pEnum(client, nullptr, &ifs) == ERROR_SUCCESS && ifs) {
                    for (DWORD i = 0; i < ifs->dwNumberOfItems; ++i) {
                        const GUID& g = ifs->InterfaceInfo[i].InterfaceGuid;
                        if (!have_guid) { first_guid = g; have_guid = true; }
                        if (trigger_scan && pScan) pScan(client, &g, nullptr, nullptr, nullptr);

                        PWLAN_AVAILABLE_NETWORK_LIST nl = nullptr;
                        DWORD flags = WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES |
                                      WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_MANUAL_HIDDEN_PROFILES;
                        DWORD lrc = pList(client, &g, flags, nullptr, &nl);
                        if (lrc != ERROR_SUCCESS) lrc = pList(client, &g, 0, nullptr, &nl);
                        if (lrc == ERROR_SUCCESS && nl) {
                            for (DWORD n = 0; n < nl->dwNumberOfItems; ++n) {
                                const auto& net = nl->Network[n];
                                if (net.dot11Ssid.uSSIDLength == 0) continue;
                                std::string ssid_utf8(reinterpret_cast<const char*>(net.dot11Ssid.ucSSID), net.dot11Ssid.uSSIDLength);
                                FlyoutNet fn;
                                fn.guid = g;
                                fn.has_guid = true;
                                fn.ssid = utf8_to_wide(ssid_utf8);
                                fn.profile = net.strProfileName;
                                fn.signal = net.wlanSignalQuality;
                                fn.connected = (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
                                fn.secured = net.bSecurityEnabled != FALSE;
                                fn.wpa3 = (net.dot11DefaultAuthAlgorithm >= 8);
                                merge_flyout_net(st->nets, fn);
                            }
                            pFree(nl);
                        } else {
                            last_err = lrc;
                        }

                        if (pProfs) {
                            PWLAN_PROFILE_INFO_LIST pl = nullptr;
                            if (pProfs(client, &g, nullptr, &pl) == ERROR_SUCCESS && pl) {
                                for (DWORD p = 0; p < pl->dwNumberOfItems; ++p) {
                                    if (!pl->ProfileInfo[p].strProfileName[0]) continue;
                                    FlyoutNet fn;
                                    fn.guid = g;
                                    fn.has_guid = true;
                                    fn.ssid = pl->ProfileInfo[p].strProfileName;
                                    fn.profile = fn.ssid;
                                    fn.secured = true;
                                    fn.saved_only = true;
                                    merge_flyout_net(st->nets, fn);
                                }
                                pFree(pl);
                            }
                        }
                    }
                    pFree(ifs);
                }
                pClose(client, nullptr);
            } else {
                last_err = orc;
            }
        }
    }

    // Automatic netsh fallback if live WLANAPI scan returned 0 beacons or Access Denied
    bool any_live = false;
    for (const auto& n : st->nets) { if (!n.saved_only) { any_live = true; break; } }
    if (!any_live || last_err != ERROR_SUCCESS) {
        std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
        std::string out_nets, out_if, out_profs;
        run_hidden_command_capture(L"\"" + netsh + L"\" wlan show networks mode=bssid", out_nets, 5000);
        run_hidden_command_capture(L"\"" + netsh + L"\" wlan show interfaces", out_if, 3000);
        run_hidden_command_capture(L"\"" + netsh + L"\" wlan show profiles", out_profs, 3000);
        std::string conn_ssid = parse_netsh_connected_ssid(out_if);
        auto profs = parse_netsh_wlan_profiles(out_profs);

        for (const auto& n : parse_netsh_wlan_networks(out_nets)) {
            FlyoutNet fn;
            fn.guid = first_guid;
            fn.has_guid = have_guid;
            fn.ssid = utf8_to_wide(n.ssid);
            fn.signal = static_cast<DWORD>(n.signal_pct);
            fn.secured = n.secured;
            fn.wpa3 = n.wpa3;
            fn.connected = (!conn_ssid.empty() && conn_ssid == n.ssid);
            if (std::find(profs.begin(), profs.end(), n.ssid) != profs.end()) fn.profile = fn.ssid;
            merge_flyout_net(st->nets, fn);
        }
        for (const auto& p : profs) {
            FlyoutNet fn;
            fn.guid = first_guid;
            fn.has_guid = have_guid;
            fn.ssid = utf8_to_wide(p);
            fn.profile = fn.ssid;
            fn.secured = true;
            fn.connected = (!conn_ssid.empty() && conn_ssid == p);
            fn.saved_only = !fn.connected;
            merge_flyout_net(st->nets, fn);
        }
    }

    st->last_err = last_err;

    std::sort(st->nets.begin(), st->nets.end(), [](const FlyoutNet& a, const FlyoutNet& b) {
        if (a.connected != b.connected) return a.connected > b.connected;
        if (a.saved_only != b.saved_only) return a.saved_only < b.saved_only;
        if (a.signal != b.signal) return a.signal > b.signal;
        return a.ssid < b.ssid;
    });

    for (const auto& fn : st->nets) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(fn.ssid.c_str()));
    }

    if (st->nets.empty()) {
        const wchar_t* msg = (last_err == ERROR_ACCESS_DENIED)
            ? L"Win11 Location blocked scan"
            : L"No Wi-Fi networks detected";
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(msg));
    } else {
        SendMessageW(st->list, LB_SETCURSEL, 0, 0);
    }

    if (trigger_scan && st->hwnd && have_guid) {
        SetTimer(st->hwnd, kTimerFlyoutScan, 1800, nullptr);
    }
    if (st->hwnd) InvalidateRect(st->hwnd, nullptr, FALSE);
}

void draw_wifi_signal_bars(HDC dc, int x, int y_bottom, DWORD pct, bool active, bool secured, const FluentPalette& pal) {
    int filled = 0;
    if (pct >= 80) filled = 4;
    else if (pct >= 55) filled = 3;
    else if (pct >= 30) filled = 2;
    else if (pct > 0) filled = 1;

    HBRUSH on_br = CreateSolidBrush(active ? pal.accent : pal.text);
    HBRUSH off_br = CreateSolidBrush(pal.track_bg);
    for (int i = 0; i < 4; ++i) {
        int bx = x + i * 5;
        int bh = 5 + i * 4;
        RECT r = {bx, y_bottom - bh, bx + 3, y_bottom};
        FillRect(dc, &r, (i < filled) ? on_br : off_br);
    }
    DeleteObject(on_br);
    DeleteObject(off_br);

    // Small crisp padlock badge for secured networks
    if (secured) {
        HPEN lp = CreatePen(PS_SOLID, 1, pal.text_muted);
        HBRUSH lb = CreateSolidBrush(pal.text_muted);
        HGDIOBJ op = SelectObject(dc, lp);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        int lx = x + 21, ly = y_bottom - 5;
        Arc(dc, lx + 1, ly - 4, lx + 6, ly + 1, lx + 6, ly - 2, lx + 1, ly - 2);
        RECT body = {lx, ly - 1, lx + 7, ly + 4};
        FillRect(dc, &body, lb);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(lp);
        DeleteObject(lb);
    }
}

void connect_flyout_selected(NetFlyoutState* st, HWND hwnd) {
    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || static_cast<size_t>(sel) >= st->nets.size()) return;

    const auto& n = st->nets[static_cast<size_t>(sel)];
    if (!st->wlan_mod || !n.has_guid) {
        std::string out;
        std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
        run_hidden_command_capture(L"\"" + netsh + L"\" wlan connect name=\"" + n.ssid + L"\"", out, 5000);
        load_networks(st, false);
        return;
    }

    auto pOpen = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(st->wlan_mod, "WlanOpenHandle"));
    auto pConn = reinterpret_cast<decltype(&WlanConnect)>(GetProcAddress(st->wlan_mod, "WlanConnect"));
    auto pSetP = reinterpret_cast<decltype(&WlanSetProfile)>(GetProcAddress(st->wlan_mod, "WlanSetProfile"));
    auto pClose = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(st->wlan_mod, "WlanCloseHandle"));
    if (!pOpen || !pConn || !pClose) return;

    std::wstring profile_to_use = n.profile;
    std::wstring xml_to_set;

    if (profile_to_use.empty()) {
        std::wstring ssid, pass;
        int sec_type = 1;
        bool auto_conn = true, hidden = false;
        st->in_modal_dialog = true;
        bool ok = prompt_wifi_profile_dialog(st->hInst, hwnd, n.ssid, n.secured, n.wpa3,
                                             ssid, pass, sec_type, auto_conn, hidden);
        st->in_modal_dialog = false;
        if (!ok) return;

        WifiProfileSpec spec;
        spec.ssid = wide_to_utf8(ssid);
        spec.passphrase = wide_to_utf8(pass);
        spec.security = (sec_type == 0) ? WifiSecurityType::Open
                      : (sec_type == 2) ? WifiSecurityType::Wpa3Personal
                                        : WifiSecurityType::Wpa2Personal;
        spec.auto_connect = auto_conn;
        spec.hidden_ssid = hidden;
        std::string xml_utf8 = generate_wlan_profile_xml(spec);
        if (xml_utf8.empty()) return;
        xml_to_set = utf8_to_wide(xml_utf8);
        profile_to_use = ssid;
    }

    DWORD ver = 0;
    HANDLE c = nullptr;
    DWORD orc = pOpen(2, nullptr, &ver, &c);
    if (orc != ERROR_SUCCESS) orc = pOpen(1, nullptr, &ver, &c);
    if (orc == ERROR_SUCCESS && c) {
        if (!xml_to_set.empty() && pSetP) {
            DWORD reason = 0;
            pSetP(c, &n.guid, 0, xml_to_set.c_str(), nullptr, TRUE, nullptr, &reason);
        }
        WLAN_CONNECTION_PARAMETERS p = {};
        p.wlanConnectionMode = wlan_connection_mode_profile;
        p.strProfile = profile_to_use.c_str();
        p.dot11BssType = dot11_BSS_type_any;
        pConn(c, &n.guid, &p, nullptr);
        pClose(c, nullptr);
    }
    load_networks(st, false);
}

LRESULT CALLBACK nf_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<NetFlyoutState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<NetFlyoutState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);
            FluentPalette pal = get_fluent_palette(st->dark);
            st->bg_brush = CreateSolidBrush(pal.bg);

            HWND b_scan = CreateWindowExW(0, L"BUTTON", L"Scan",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kNfW - 102, 11, 52, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_SCAN), st->hInst, nullptr);
            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kNfW - 44, 11, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_CLOSE), st->hInst, nullptr);

            st->list = CreateWindowExW(0, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                14, 52, kNfW - 28, 308, hwnd, reinterpret_cast<HMENU>(ID_NF_LIST), st->hInst, nullptr);

            HWND b_conn = CreateWindowExW(0, L"BUTTON", L"Connect",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                14, 370, 168, 32, hwnd, reinterpret_cast<HMENU>(ID_NF_CONNECT), st->hInst, nullptr);
            HWND b_disc = CreateWindowExW(0, L"BUTTON", L"Disconnect",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                190, 370, 168, 32, hwnd, reinterpret_cast<HMENU>(ID_NF_DISCONNECT), st->hInst, nullptr);
            HWND b_set = CreateWindowExW(0, L"BUTTON", L"More Wi-Fi settings  \u203A",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                14, 408, kNfW - 28, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_SETTINGS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_scan,  L"Trigger a fresh live WLAN beacon scan.");
            add_tooltip(tip, hwnd, b_close, L"Close Wi-Fi flyout (Esc).");
            add_tooltip(tip, hwnd, b_conn,  L"Connect to the selected Wi-Fi network (prompts for password if new).");
            add_tooltip(tip, hwnd, b_disc,  L"Disconnect from the active Wi-Fi network.");
            add_tooltip(tip, hwnd, b_set,   L"Open the full Win32Bridge Wi-Fi Manager & Location Fix tool.");

            load_networks(st, true);
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlID == ID_NF_LIST) {
                mis->itemHeight = 56;
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            FluentPalette pal = get_fluent_palette(st->dark);

            if (dis->CtlID == ID_NF_LIST) {
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH bg = CreateSolidBrush(pal.bg);
                FillRect(dc, &r, bg);
                DeleteObject(bg);

                if (dis->itemID == static_cast<UINT>(-1)) return TRUE;
                bool selected = (dis->itemState & ODS_SELECTED) != 0;
                RECT card = {r.left + 1, r.top + 3, r.right - 2, r.bottom - 3};

                if (st->nets.empty()) {
                    draw_fluent_card(dc, card, pal, 10, false);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, pal.text);
                    HGDIOBJ of = SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
                    RECT t1 = {card.left + 14, card.top + 8, card.right - 12, card.top + 27};
                    const wchar_t* head = (st->last_err == ERROR_ACCESS_DENIED)
                        ? L"Windows Location blocked Wi-Fi scan"
                        : L"No Wi-Fi networks detected";
                    DrawTextW(dc, head, -1, &t1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SetTextColor(dc, pal.text_muted);
                    SelectObject(dc, get_fluent_font(11, FW_NORMAL));
                    RECT t2 = {card.left + 14, card.top + 27, card.right - 12, card.bottom - 6};
                    const wchar_t* sub = (st->last_err == ERROR_ACCESS_DENIED)
                        ? L"Click More Wi-Fi settings below to unlock Location"
                        : L"Click Scan to refresh or open More Wi-Fi settings";
                    DrawTextW(dc, sub, -1, &t2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(dc, of);
                    return TRUE;
                }

                if (dis->itemID >= st->nets.size()) return TRUE;
                const auto& fn = st->nets[dis->itemID];

                // Draw WinUI 3 elevated network card
                HBRUSH cbr = CreateSolidBrush(selected ? pal.card_hover : pal.card);
                HPEN cpen = CreatePen(PS_SOLID, (selected || fn.connected) ? 1 : 1,
                                      (selected || fn.connected) ? pal.accent : pal.border);
                HGDIOBJ ob = SelectObject(dc, cbr);
                HGDIOBJ op = SelectObject(dc, cpen);
                RoundRect(dc, card.left, card.top, card.right, card.bottom, 10, 10);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(cbr);
                DeleteObject(cpen);

                if (selected || fn.connected) {
                    HBRUSH pbr = CreateSolidBrush(pal.accent);
                    HPEN ppen = CreatePen(PS_SOLID, 1, pal.accent);
                    HGDIOBJ ob2 = SelectObject(dc, pbr);
                    HGDIOBJ op2 = SelectObject(dc, ppen);
                    RoundRect(dc, card.left + 4, card.top + 11, card.left + 8, card.bottom - 11, 4, 4);
                    SelectObject(dc, ob2);
                    SelectObject(dc, op2);
                    DeleteObject(pbr);
                    DeleteObject(ppen);
                }

                draw_wifi_signal_bars(dc, card.left + 16, card.top + 33,
                                      fn.saved_only ? 0 : fn.signal,
                                      fn.connected || selected, fn.secured, pal);

                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, pal.text);
                HGDIOBJ of = SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
                RECT t1 = {card.left + 52, card.top + 7, card.right - 12, card.top + 26};
                DrawTextW(dc, fn.ssid.c_str(), -1, &t1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                std::wstring sub;
                if (fn.connected) {
                    sub = fn.secured ? L"Connected, secured" : L"Connected, open";
                    if (fn.signal > 0) sub += L"  \u2022  " + std::to_wstring(fn.signal) + L"%";
                } else if (fn.saved_only) {
                    sub = L"Saved Wi-Fi profile (out of range)";
                } else {
                    sub = fn.wpa3 ? L"WPA3 Secured" : (fn.secured ? L"Secured" : L"Open network");
                    sub += L"  \u2022  " + std::to_wstring(fn.signal) + L"%";
                    if (!fn.profile.empty()) sub += L"  \u2022  Saved";
                }

                SetTextColor(dc, fn.connected ? pal.accent : pal.text_muted);
                SelectObject(dc, get_fluent_font(11, fn.connected ? FW_SEMIBOLD : FW_NORMAL));
                RECT t2 = {card.left + 52, card.top + 27, card.right - 12, card.bottom - 6};
                DrawTextW(dc, sub.c_str(), -1, &t2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }

            if (dis->CtlID == ID_NF_CONNECT) {
                draw_fluent_button(dis, FluentBtnStyle::Accent, st->dark);
                return TRUE;
            }
            if (dis->CtlID == ID_NF_DISCONNECT) {
                draw_fluent_button(dis, FluentBtnStyle::Standard, st->dark);
                return TRUE;
            }
            draw_fluent_button(dis, FluentBtnStyle::Subtle, st->dark);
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

            // Cobalt accent pill + header title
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
            RECT htr = {28, 12, kNfW - 110, 38};
            DrawTextW(dc, L"Wi-Fi Networks", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);

            // Subtle divider above footer buttons
            HPEN dpen = CreatePen(PS_SOLID, 1, pal.border);
            HGDIOBJ odp = SelectObject(dc, dpen);
            MoveToEx(dc, 14, 363, nullptr);
            LineTo(dc, kNfW - 14, 363);
            SelectObject(dc, odp);
            DeleteObject(dpen);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_TIMER:
            if (wp == kTimerFlyoutScan) {
                KillTimer(hwnd, kTimerFlyoutScan);
                load_networks(st, false);
            }
            return 0;

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && st && !st->in_modal_dialog) DestroyWindow(hwnd);
            return 0;

        case WM_COMMAND:
            if (LOWORD(wp) == ID_NF_LIST && HIWORD(wp) == LBN_DBLCLK) {
                connect_flyout_selected(st, hwnd);
                return 0;
            }
            switch (LOWORD(wp)) {
                case ID_NF_CLOSE:
                    DestroyWindow(hwnd);
                    break;
                case ID_NF_SCAN:
                    load_networks(st, true);
                    break;
                case ID_NF_SETTINGS:
                    launch_sibling_exe(L"Win32Bridge.exe", L"--applet wifi");
                    DestroyWindow(hwnd);
                    break;
                case ID_NF_CONNECT:
                    connect_flyout_selected(st, hwnd);
                    break;
                case ID_NF_DISCONNECT: {
                    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
                    if (sel >= 0 && static_cast<size_t>(sel) < st->nets.size() && st->wlan_mod && st->nets[static_cast<size_t>(sel)].has_guid) {
                        auto pOpen = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(st->wlan_mod, "WlanOpenHandle"));
                        auto pDisc = reinterpret_cast<decltype(&WlanDisconnect)>(GetProcAddress(st->wlan_mod, "WlanDisconnect"));
                        auto pClose = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(st->wlan_mod, "WlanCloseHandle"));
                        if (pOpen && pDisc && pClose) {
                            DWORD ver = 0;
                            HANDLE c = nullptr;
                            DWORD orc = pOpen(2, nullptr, &ver, &c);
                            if (orc != ERROR_SUCCESS) orc = pOpen(1, nullptr, &ver, &c);
                            if (orc == ERROR_SUCCESS && c) {
                                pDisc(c, &st->nets[static_cast<size_t>(sel)].guid, nullptr);
                                pClose(c, nullptr);
                            }
                        }
                        load_networks(st, false);
                    }
                    break;
                }
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerFlyoutScan);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_network(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = nf_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_NetFlyout";
    RegisterClassExW(&wc);

    NetFlyoutState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Available Networks",
        WS_POPUP,
        0, 0, kNfW, kNfH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    position_bottom_right_flyout(hwnd, kNfW, kNfH);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
