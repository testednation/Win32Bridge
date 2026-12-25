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
    bool in_modal_dialog = false;
    std::vector<FlyoutNet> nets;

    ~NetFlyoutState() {
        if (wlan_mod) FreeLibrary(wlan_mod);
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

    std::sort(st->nets.begin(), st->nets.end(), [](const FlyoutNet& a, const FlyoutNet& b) {
        if (a.connected != b.connected) return a.connected > b.connected;
        if (a.saved_only != b.saved_only) return a.saved_only < b.saved_only;
        if (a.signal != b.signal) return a.signal > b.signal;
        return a.ssid < b.ssid;
    });

    for (const auto& fn : st->nets) {
        std::wstring row = (fn.connected ? L"[*] " : L"    ") + fn.ssid +
                           (fn.saved_only ? L"   (Saved Profile)"
                                          : (L"   (" + std::to_wstring(fn.signal) + L"%" +
                                             (fn.secured ? L", Secured)" : L", Open)")));
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
    }

    if (st->nets.empty()) {
        if (last_err == ERROR_ACCESS_DENIED) {
            SendMessageW(st->list, LB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(L"Win11 Location blocked scan — click Full Settings -> Fix Location!"));
        } else {
            SendMessageW(st->list, LB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(L"No Wi-Fi networks found (click Scan or Full Settings)."));
        }
    }

    if (trigger_scan && st->hwnd && have_guid) {
        SetTimer(st->hwnd, kTimerFlyoutScan, 1800, nullptr);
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

            HWND title = CreateWindowExW(0, L"STATIC", L"Select a network or click Scan (Esc closes):",
                WS_CHILD | WS_VISIBLE, 12, 10, 240, 20, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Scan", WS_CHILD | WS_VISIBLE,
                258, 6, 48, 22, hwnd, reinterpret_cast<HMENU>(ID_NF_SCAN), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                310, 6, 24, 22, hwnd, reinterpret_cast<HMENU>(ID_NF_CLOSE), st->hInst, nullptr);

            st->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                12, 36, 322, 224, hwnd, reinterpret_cast<HMENU>(ID_NF_LIST), st->hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Connect", WS_CHILD | WS_VISIBLE,
                12, 270, 96, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_CONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Disconnect", WS_CHILD | WS_VISIBLE,
                114, 270, 96, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_DISCONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Full Settings", WS_CHILD | WS_VISIBLE,
                216, 270, 118, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_SETTINGS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            load_networks(st, true);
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
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_NetFlyout";
    RegisterClassExW(&wc);

    NetFlyoutState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Available Networks",
        WS_POPUP | WS_BORDER,
        0, 0, 348, 312, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst, L"Available Wi-Fi Networks", L"", true);
    position_bottom_right_flyout(hwnd, 348, 312 + kCompactHeaderH);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
