#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/wifi_xml.h"
#include "w32b/win32_ui.h"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commctrl.h>
#include <iphlpapi.h>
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

enum WifiDlgCtrl {
    ID_WD_SSID = 1201,
    ID_WD_SEC = 1202,
    ID_WD_PASS = 1203,
    ID_WD_SHOW = 1204,
    ID_WD_AUTO = 1205,
    ID_WD_HIDDEN = 1206,
    ID_WD_OK = 1207,
    ID_WD_CANCEL = 1208,
};

struct WifiDlgState {
    HINSTANCE hInst = nullptr;
    HWND edit_ssid = nullptr;
    HWND cb_sec = nullptr;
    HWND edit_pass = nullptr;
    HWND chk_show = nullptr;
    HWND chk_auto = nullptr;
    HWND chk_hidden = nullptr;

    std::wstring init_ssid;
    int init_sec = 1;
    bool accepted = false;
    bool closed = false;

    std::wstring res_ssid;
    std::wstring res_pass;
    int res_sec = 1;
    bool res_auto = true;
    bool res_hidden = false;
};

LRESULT CALLBACK wifi_dlg_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<WifiDlgState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<WifiDlgState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            apply_app_icon(st->hInst, hwnd);

            CreateWindowExW(0, L"STATIC", L"Network Name (SSID):", WS_CHILD | WS_VISIBLE, 14, 14, 150, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_ssid = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->init_ssid.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 14, 36, 336, 24,
                hwnd, reinterpret_cast<HMENU>(ID_WD_SSID), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Security Type:", WS_CHILD | WS_VISIBLE, 14, 68, 150, 20, hwnd, nullptr, st->hInst, nullptr);
            st->cb_sec = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST, 14, 90, 336, 120,
                hwnd, reinterpret_cast<HMENU>(ID_WD_SEC), st->hInst, nullptr);
            SendMessageW(st->cb_sec, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Open (No Password)"));
            SendMessageW(st->cb_sec, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WPA2-Personal (AES)"));
            SendMessageW(st->cb_sec, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"WPA3-Personal (SAE / AES)"));
            SendMessageW(st->cb_sec, CB_SETCURSEL, st->init_sec, 0);

            CreateWindowExW(0, L"STATIC", L"Passphrase (8-63 characters):", WS_CHILD | WS_VISIBLE, 14, 124, 220, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_pass = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_PASSWORD, 14, 146, 336, 24,
                hwnd, reinterpret_cast<HMENU>(ID_WD_PASS), st->hInst, nullptr);
            EnableWindow(st->edit_pass, st->init_sec != 0);

            st->chk_show = CreateWindowExW(0, L"BUTTON", L"Show passphrase",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 14, 176, 150, 22,
                hwnd, reinterpret_cast<HMENU>(ID_WD_SHOW), st->hInst, nullptr);
            st->chk_auto = CreateWindowExW(0, L"BUTTON", L"Connect automatically",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 14, 200, 170, 22,
                hwnd, reinterpret_cast<HMENU>(ID_WD_AUTO), st->hInst, nullptr);
            SendMessageW(st->chk_auto, BM_SETCHECK, BST_CHECKED, 0);
            st->chk_hidden = CreateWindowExW(0, L"BUTTON", L"Hidden network (non-broadcast)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 190, 200, 175, 22,
                hwnd, reinterpret_cast<HMENU>(ID_WD_HIDDEN), st->hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Save && Connect", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                148, 234, 114, 28, hwnd, reinterpret_cast<HMENU>(ID_WD_OK), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE,
                270, 234, 80, 28, hwnd, reinterpret_cast<HMENU>(ID_WD_CANCEL), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SetFocus(st->init_ssid.empty() ? st->edit_ssid : (st->init_sec == 0 ? st->cb_sec : st->edit_pass));
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_WD_SEC && HIWORD(wp) == CBN_SELCHANGE) {
                int sel = static_cast<int>(SendMessageW(st->cb_sec, CB_GETCURSEL, 0, 0));
                EnableWindow(st->edit_pass, sel != 0);
                return 0;
            }
            if (id == ID_WD_SHOW) {
                bool show = (SendMessageW(st->chk_show, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SendMessageW(st->edit_pass, EM_SETPASSWORDCHAR, show ? 0 : L'*', 0);
                InvalidateRect(st->edit_pass, nullptr, TRUE);
                return 0;
            }
            if (id == ID_WD_OK) {
                wchar_t sbuf[128] = {}, pbuf[128] = {};
                GetWindowTextW(st->edit_ssid, sbuf, 127);
                GetWindowTextW(st->edit_pass, pbuf, 127);
                st->res_ssid = sbuf;
                st->res_pass = pbuf;
                st->res_sec = static_cast<int>(SendMessageW(st->cb_sec, CB_GETCURSEL, 0, 0));
                st->res_auto = (SendMessageW(st->chk_auto, BM_GETCHECK, 0, 0) == BST_CHECKED);
                st->res_hidden = (SendMessageW(st->chk_hidden, BM_GETCHECK, 0, 0) == BST_CHECKED);

                WifiProfileSpec spec;
                spec.ssid = wide_to_utf8(st->res_ssid);
                spec.passphrase = wide_to_utf8(st->res_pass);
                spec.security = (st->res_sec == 0) ? WifiSecurityType::Open
                              : (st->res_sec == 2) ? WifiSecurityType::Wpa3Personal
                                                   : WifiSecurityType::Wpa2Personal;
                spec.auto_connect = st->res_auto;
                spec.hidden_ssid = st->res_hidden;
                std::string err;
                if (generate_wlan_profile_xml(spec, &err).empty()) {
                    MessageBoxW(hwnd, utf8_to_wide(err).c_str(), L"Invalid Wi-Fi Profile", MB_OK | MB_ICONWARNING);
                    return 0;
                }
                st->accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (id == ID_WD_CANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        }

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

enum WifiCtrl {
    ID_LV_WIFI = 1001,
    ID_LV_ADAPTERS = 1002,
    ID_BTN_SCAN = 1003,
    ID_BTN_CONNECT = 1004,
    ID_BTN_DISCONNECT = 1005,
    ID_BTN_NEW_PROFILE = 1006,
    ID_BTN_FORGET = 1007,
    ID_BTN_NCPA = 1008,
    ID_BTN_PROXY = 1009,
    ID_BTN_VPN = 1010,
    ID_LBL_STATUS = 1011,
    ID_BTN_FIX_LOC = 1012,
    ID_BTN_MODE_TOGGLE = 1013,
};

constexpr UINT_PTR kTimerPostScan = 101;
constexpr UINT WM_WIFI_APPLY_MODE = WM_APP + 91;

struct WlanApi {
    HMODULE mod = nullptr;
    decltype(&WlanOpenHandle) OpenHandle = nullptr;
    decltype(&WlanCloseHandle) CloseHandle = nullptr;
    decltype(&WlanEnumInterfaces) EnumInterfaces = nullptr;
    decltype(&WlanScan) Scan = nullptr;
    decltype(&WlanGetAvailableNetworkList) GetAvailableNetworkList = nullptr;
    decltype(&WlanGetProfileList) GetProfileList = nullptr;
    decltype(&WlanConnect) Connect = nullptr;
    decltype(&WlanDisconnect) Disconnect = nullptr;
    decltype(&WlanSetProfile) SetProfile = nullptr;
    decltype(&WlanDeleteProfile) DeleteProfile = nullptr;
    decltype(&WlanFreeMemory) FreeMemory = nullptr;

    bool load() {
        mod = LoadLibraryW(L"wlanapi.dll");
        if (!mod) return false;
        OpenHandle = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(mod, "WlanOpenHandle"));
        CloseHandle = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(mod, "WlanCloseHandle"));
        EnumInterfaces = reinterpret_cast<decltype(&WlanEnumInterfaces)>(GetProcAddress(mod, "WlanEnumInterfaces"));
        Scan = reinterpret_cast<decltype(&WlanScan)>(GetProcAddress(mod, "WlanScan"));
        GetAvailableNetworkList = reinterpret_cast<decltype(&WlanGetAvailableNetworkList)>(GetProcAddress(mod, "WlanGetAvailableNetworkList"));
        GetProfileList = reinterpret_cast<decltype(&WlanGetProfileList)>(GetProcAddress(mod, "WlanGetProfileList"));
        Connect = reinterpret_cast<decltype(&WlanConnect)>(GetProcAddress(mod, "WlanConnect"));
        Disconnect = reinterpret_cast<decltype(&WlanDisconnect)>(GetProcAddress(mod, "WlanDisconnect"));
        SetProfile = reinterpret_cast<decltype(&WlanSetProfile)>(GetProcAddress(mod, "WlanSetProfile"));
        DeleteProfile = reinterpret_cast<decltype(&WlanDeleteProfile)>(GetProcAddress(mod, "WlanDeleteProfile"));
        FreeMemory = reinterpret_cast<decltype(&WlanFreeMemory)>(GetProcAddress(mod, "WlanFreeMemory"));
        return OpenHandle && CloseHandle && EnumInterfaces && GetAvailableNetworkList && FreeMemory;
    }

    DWORD open_compat(HANDLE* out_client) const {
        if (!OpenHandle) return ERROR_PROC_NOT_FOUND;
        DWORD ver = 0;
        DWORD rc = OpenHandle(2, nullptr, &ver, out_client);
        if (rc != ERROR_SUCCESS) {
            rc = OpenHandle(1, nullptr, &ver, out_client); // Windows XP SP3 fallback
        }
        return rc;
    }

    ~WlanApi() {
        if (mod) FreeLibrary(mod);
    }
};

struct NetRow {
    GUID iface_guid = {};
    bool has_guid = false;
    std::wstring ssid;
    std::wstring profile_name;
    std::wstring auth_label;
    DWORD signal = 0;
    bool connected = false;
    bool security = false;
    bool wpa3 = false;
    bool saved_only = false;
};

struct WifiState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND lbl_wifi = nullptr;
    HWND lv_wifi = nullptr;
    HWND lv_adapters = nullptr;
    HWND lbl_status = nullptr;
    HWND btn_scan = nullptr;
    HWND btn_conn = nullptr;
    HWND btn_disc = nullptr;
    HWND btn_loc = nullptr;
    HWND btn_mode = nullptr;
    std::vector<HWND> adv_ctrls;
    bool simple_mode = true;
    WlanApi wlan;
    bool wlan_ok = false;
    GUID primary_guid = {};
    bool has_primary_guid = false;
    std::vector<NetRow> rows;
};

const wchar_t* auth_name(DOT11_AUTH_ALGORITHM a) {
    switch (a) {
        case DOT11_AUTH_ALGO_80211_OPEN:       return L"Open";
        case DOT11_AUTH_ALGO_WPA:              return L"WPA-Enterprise";
        case DOT11_AUTH_ALGO_WPA_PSK:          return L"WPA-Personal";
        case DOT11_AUTH_ALGO_RSNA:             return L"WPA2-Enterprise";
        case DOT11_AUTH_ALGO_RSNA_PSK:         return L"WPA2-Personal";
        default:                               return L"WPA3 / Secured";
    }
}

void merge_or_push_row(std::vector<NetRow>& rows, const NetRow& cand) {
    if (cand.ssid.empty()) return;
    for (auto& ex : rows) {
        if (ex.ssid == cand.ssid) {
            if (cand.signal > ex.signal) ex.signal = cand.signal;
            if (cand.connected) ex.connected = true;
            if (ex.profile_name.empty() && !cand.profile_name.empty()) ex.profile_name = cand.profile_name;
            if (!cand.saved_only) ex.saved_only = false;
            if (!ex.has_guid && cand.has_guid) { ex.iface_guid = cand.iface_guid; ex.has_guid = true; }
            if (ex.auth_label.empty() || ex.auth_label == L"Saved Profile") ex.auth_label = cand.auth_label;
            return;
        }
    }
    rows.push_back(cand);
}

void enable_win11_location_for_wifi(HWND hwnd, WifiState* st) {
    const wchar_t* keys[] = {
        L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location",
        L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\location\\NonPackaged"
    };
    const wchar_t* allow = L"Allow";
    DWORD cb = static_cast<DWORD>((wcslen(allow) + 1) * sizeof(wchar_t));
    for (const wchar_t* k : keys) {
        HKEY hk = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, k, 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
            RegSetValueExW(hk, L"Value", 0, REG_SZ, reinterpret_cast<const BYTE*>(allow), cb);
            RegCloseKey(hk);
        }
    }
    SetWindowTextW(st->lbl_status,
        L"Enabled Desktop Location consent for Wi-Fi scanning (Win11 24H2+). Re-scanning networks...");
    PostMessageW(hwnd, WM_COMMAND, ID_BTN_SCAN, 0);
}

void refresh_adapters(WifiState* st) {
    ListView_DeleteAllItems(st->lv_adapters);
    ULONG buf_len = 16384;
    std::vector<BYTE> buf(buf_len);
    DWORD rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
                                    reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &buf_len);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(buf_len);
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, nullptr,
                                  reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &buf_len);
    }
    if (rc != ERROR_SUCCESS) return;

    for (auto* a = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()); a != nullptr; a = a->Next) {
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        std::wstring ip_str = L"-";
        for (auto* ua = a->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (ua->Address.lpSockaddr && ua->Address.lpSockaddr->sa_family == AF_INET) {
                auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                const unsigned char* b = reinterpret_cast<const unsigned char*>(&sin->sin_addr);
                wchar_t ipbuf[32] = {};
                swprintf(ipbuf, 32, L"%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
                ip_str = ipbuf;
                break;
            }
        }
        std::wstring status = (a->OperStatus == IfOperStatusUp) ? L"Up" : L"Disconnected";
        lv_add_row(st->lv_adapters, {
            a->FriendlyName ? a->FriendlyName : L"(Unknown)",
            a->Description ? a->Description : L"",
            status,
            ip_str
        });
    }
}

void collect_netsh_fallback(WifiState* st) {
    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
    std::string out_nets, out_if, out_profs;
    run_hidden_command_capture(L"\"" + netsh + L"\" wlan show networks mode=bssid", out_nets, 6000);
    run_hidden_command_capture(L"\"" + netsh + L"\" wlan show interfaces", out_if, 4000);
    run_hidden_command_capture(L"\"" + netsh + L"\" wlan show profiles", out_profs, 4000);

    std::string conn_ssid = parse_netsh_connected_ssid(out_if);
    auto saved_profs = parse_netsh_wlan_profiles(out_profs);
    auto nets = parse_netsh_wlan_networks(out_nets);

    for (const auto& n : nets) {
        NetRow row;
        if (st->has_primary_guid) { row.iface_guid = st->primary_guid; row.has_guid = true; }
        row.ssid = utf8_to_wide(n.ssid);
        row.signal = static_cast<DWORD>(n.signal_pct);
        row.security = n.secured;
        row.wpa3 = n.wpa3;
        row.auth_label = n.auth.empty() ? (n.secured ? L"Secured" : L"Open") : utf8_to_wide(n.auth);
        row.connected = (!conn_ssid.empty() && conn_ssid == n.ssid);
        if (std::find(saved_profs.begin(), saved_profs.end(), n.ssid) != saved_profs.end()) {
            row.profile_name = row.ssid;
        }
        merge_or_push_row(st->rows, row);
    }

    // Also include saved profiles not currently broadcasting
    for (const auto& p : saved_profs) {
        NetRow row;
        if (st->has_primary_guid) { row.iface_guid = st->primary_guid; row.has_guid = true; }
        row.ssid = utf8_to_wide(p);
        row.profile_name = row.ssid;
        row.auth_label = L"Saved Profile";
        row.signal = 0;
        row.connected = (!conn_ssid.empty() && conn_ssid == p);
        row.security = true;
        row.saved_only = !row.connected;
        merge_or_push_row(st->rows, row);
    }
}

void refresh_wifi(WifiState* st, bool trigger_scan) {
    ListView_DeleteAllItems(st->lv_wifi);
    st->rows.clear();
    st->has_primary_guid = false;

    DWORD last_list_err = ERROR_SUCCESS;
    DWORD iface_count = 0;
    bool used_netsh = false;

    if (st->wlan_ok) {
        HANDLE client = nullptr;
        DWORD open_rc = st->wlan.open_compat(&client);
        if (open_rc == ERROR_SUCCESS && client) {
            PWLAN_INTERFACE_INFO_LIST if_list = nullptr;
            if (st->wlan.EnumInterfaces(client, nullptr, &if_list) == ERROR_SUCCESS && if_list) {
                iface_count = if_list->dwNumberOfItems;
                for (DWORD i = 0; i < if_list->dwNumberOfItems; ++i) {
                    const WLAN_INTERFACE_INFO& info = if_list->InterfaceInfo[i];
                    if (!st->has_primary_guid) {
                        st->primary_guid = info.InterfaceGuid;
                        st->has_primary_guid = true;
                    }
                    if (trigger_scan && st->wlan.Scan) {
                        st->wlan.Scan(client, &info.InterfaceGuid, nullptr, nullptr, nullptr);
                    }

                    PWLAN_AVAILABLE_NETWORK_LIST net_list = nullptr;
                    DWORD flags = WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_ADHOC_PROFILES |
                                  WLAN_AVAILABLE_NETWORK_INCLUDE_ALL_MANUAL_HIDDEN_PROFILES;
                    DWORD lrc = st->wlan.GetAvailableNetworkList(client, &info.InterfaceGuid, flags, nullptr, &net_list);
                    if (lrc != ERROR_SUCCESS) {
                        lrc = st->wlan.GetAvailableNetworkList(client, &info.InterfaceGuid, 0, nullptr, &net_list);
                    }
                    if (lrc == ERROR_SUCCESS && net_list) {
                        for (DWORD n = 0; n < net_list->dwNumberOfItems; ++n) {
                            const WLAN_AVAILABLE_NETWORK& net = net_list->Network[n];
                            if (net.dot11Ssid.uSSIDLength == 0) continue;
                            std::string ssid_utf8(reinterpret_cast<const char*>(net.dot11Ssid.ucSSID),
                                                  net.dot11Ssid.uSSIDLength);
                            NetRow row;
                            row.iface_guid = info.InterfaceGuid;
                            row.has_guid = true;
                            row.ssid = utf8_to_wide(ssid_utf8);
                            row.profile_name = net.strProfileName;
                            row.signal = net.wlanSignalQuality;
                            row.connected = (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
                            row.security = net.bSecurityEnabled != FALSE;
                            row.wpa3 = (net.dot11DefaultAuthAlgorithm >= 8);
                            row.auth_label = row.security ? auth_name(net.dot11DefaultAuthAlgorithm) : L"Open";
                            merge_or_push_row(st->rows, row);
                        }
                        st->wlan.FreeMemory(net_list);
                    } else {
                        last_list_err = lrc;
                    }

                    // Merge saved WLAN profiles so users ALWAYS see known networks even when Win11 Location blocks live beacons
                    if (st->wlan.GetProfileList) {
                        PWLAN_PROFILE_INFO_LIST plist = nullptr;
                        if (st->wlan.GetProfileList(client, &info.InterfaceGuid, nullptr, &plist) == ERROR_SUCCESS && plist) {
                            for (DWORD p = 0; p < plist->dwNumberOfItems; ++p) {
                                if (!plist->ProfileInfo[p].strProfileName[0]) continue;
                                NetRow row;
                                row.iface_guid = info.InterfaceGuid;
                                row.has_guid = true;
                                row.ssid = plist->ProfileInfo[p].strProfileName;
                                row.profile_name = plist->ProfileInfo[p].strProfileName;
                                row.auth_label = L"Saved Profile";
                                row.security = true;
                                row.saved_only = true;
                                merge_or_push_row(st->rows, row);
                            }
                            st->wlan.FreeMemory(plist);
                        }
                    }
                }
                st->wlan.FreeMemory(if_list);
            }
            st->wlan.CloseHandle(client, nullptr);
        } else {
            last_list_err = open_rc;
        }
    }

    // Automatic netsh fallback whenever WLANAPI returned an error or found 0 live beacons
    bool any_live = false;
    for (const auto& r : st->rows) {
        if (!r.saved_only) { any_live = true; break; }
    }
    if (!any_live || last_list_err != ERROR_SUCCESS) {
        size_t before = st->rows.size();
        collect_netsh_fallback(st);
        if (st->rows.size() > before) used_netsh = true;
    }

    // Sort: Connected first, then strongest signal, then alphabetical
    std::sort(st->rows.begin(), st->rows.end(), [](const NetRow& a, const NetRow& b) {
        if (a.connected != b.connected) return a.connected > b.connected;
        if (a.saved_only != b.saved_only) return a.saved_only < b.saved_only;
        if (a.signal != b.signal) return a.signal > b.signal;
        return a.ssid < b.ssid;
    });

    for (size_t idx = 0; idx < st->rows.size(); ++idx) {
        const auto& row = st->rows[idx];
        std::wstring sig = row.saved_only ? L"—" : (std::to_wstring(row.signal) + L"%");
        std::wstring status = row.connected ? L"Connected"
                            : (row.saved_only ? L"Saved (Out of Range / Scan Blocked)"
                            : (row.profile_name.empty() ? L"Available" : L"Saved Profile"));
        lv_add_row(st->lv_wifi, {row.ssid, sig, row.auth_label, status}, static_cast<LPARAM>(idx));
    }

    // Schedule delayed post-scan refresh so async WlanScan results automatically appear after 1.8s
    if (trigger_scan && st->hwnd && st->wlan_ok && iface_count > 0) {
        SetTimer(st->hwnd, kTimerPostScan, 1800, nullptr);
    }

    if (last_list_err == ERROR_ACCESS_DENIED) {
        SetWindowTextW(st->lbl_status,
            (L"Win11 24H2 Location permission blocked live Wi-Fi scan (Error 5). Showing " +
             std::to_wstring(st->rows.size()) + L" profile(s) — click 'Fix Win11 Location Scan' to enable live SSIDs!").c_str());
    } else if (!st->wlan_ok) {
        SetWindowTextW(st->lbl_status,
            L"WLAN AutoConfig (wlanapi.dll) is unavailable on this machine (showing netsh/saved fallback if available).");
    } else if (iface_count == 0 && st->rows.empty()) {
        SetWindowTextW(st->lbl_status,
            L"No active Wi-Fi adapter found (Ethernet-only PC or WlanSvc stopped). Check 'Network Adapters (ncpa.cpl)'.");
    } else {
        std::wstring msg = L"Found " + std::to_wstring(st->rows.size()) + L" Wi-Fi network(s) across " +
                           std::to_wstring(iface_count) + L" adapter(s)" +
                           (used_netsh ? L" (with netsh fallback)." : L".") +
                           (trigger_scan ? L" Scanning for new beacons..." : L"");
        SetWindowTextW(st->lbl_status, msg.c_str());
    }
}

bool create_and_connect_profile(WifiState* st, HWND hwnd, const GUID& guid,
                                const std::wstring& default_ssid, bool default_secured, bool default_wpa3) {
    if (!st->wlan_ok || !st->wlan.SetProfile || !st->wlan.Connect) return false;
    std::wstring ssid, pass;
    int sec_type = 1;
    bool auto_conn = true, hidden = false;
    if (!prompt_wifi_profile_dialog(st->hInst, hwnd, default_ssid, default_secured, default_wpa3,
                                    ssid, pass, sec_type, auto_conn, hidden)) {
        return false;
    }

    WifiProfileSpec spec;
    spec.ssid = wide_to_utf8(ssid);
    spec.passphrase = wide_to_utf8(pass);
    spec.security = (sec_type == 0) ? WifiSecurityType::Open
                  : (sec_type == 2) ? WifiSecurityType::Wpa3Personal
                                    : WifiSecurityType::Wpa2Personal;
    spec.auto_connect = auto_conn;
    spec.hidden_ssid = hidden;

    std::string err;
    std::string xml_utf8 = generate_wlan_profile_xml(spec, &err);
    if (xml_utf8.empty()) {
        SetWindowTextW(st->lbl_status, utf8_to_wide(err).c_str());
        return false;
    }
    std::wstring xml_w = utf8_to_wide(xml_utf8);

    HANDLE client = nullptr;
    if (st->wlan.open_compat(&client) != ERROR_SUCCESS) return false;

    DWORD reason = 0;
    DWORD rc = st->wlan.SetProfile(client, &guid, 0, xml_w.c_str(), nullptr, TRUE, nullptr, &reason);
    if (rc == ERROR_SUCCESS) {
        WLAN_CONNECTION_PARAMETERS params = {};
        params.wlanConnectionMode = wlan_connection_mode_profile;
        params.strProfile = ssid.c_str();
        params.dot11BssType = dot11_BSS_type_any;
        DWORD crc = st->wlan.Connect(client, &guid, &params, nullptr);
        SetWindowTextW(st->lbl_status,
            crc == ERROR_SUCCESS
                ? (L"Saved WLAN profile and connecting to " + ssid + L"...").c_str()
                : (L"Profile saved, but WlanConnect returned error " + std::to_wstring(crc) + L".").c_str());
    } else {
        SetWindowTextW(st->lbl_status,
            (L"WlanSetProfile failed (error " + std::to_wstring(rc) + L", reason " + std::to_wstring(reason) + L").").c_str());
    }
    st->wlan.CloseHandle(client, nullptr);
    return rc == ERROR_SUCCESS;
}

void connect_selected(WifiState* st, HWND hwnd) {
    int sel = ListView_GetNextItem(st->lv_wifi, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size()) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];

    if (!st->wlan_ok || !st->wlan.Connect || !row.has_guid) {
        std::string out;
        std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
        run_hidden_command_capture(L"\"" + netsh + L"\" wlan connect name=\"" + row.ssid + L"\"", out, 5000);
        SetWindowTextW(st->lbl_status, (L"Requested connection via netsh to " + row.ssid).c_str());
        return;
    }

    if (row.profile_name.empty()) {
        create_and_connect_profile(st, hwnd, row.iface_guid, row.ssid, row.security, row.wpa3);
        return;
    }

    HANDLE client = nullptr;
    if (st->wlan.open_compat(&client) == ERROR_SUCCESS) {
        WLAN_CONNECTION_PARAMETERS params = {};
        params.wlanConnectionMode = wlan_connection_mode_profile;
        params.strProfile = row.profile_name.c_str();
        params.dot11BssType = dot11_BSS_type_any;
        DWORD rc = st->wlan.Connect(client, &row.iface_guid, &params, nullptr);
        st->wlan.CloseHandle(client, nullptr);
        if (rc == ERROR_SUCCESS) {
            SetWindowTextW(st->lbl_status, (L"Connecting to " + row.ssid + L"...").c_str());
        } else {
            SetWindowTextW(st->lbl_status, (L"WlanConnect failed (error " + std::to_wstring(rc) + L").").c_str());
        }
    }
}

void forget_selected(WifiState* st) {
    int sel = ListView_GetNextItem(st->lv_wifi, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size() || !st->wlan_ok || !st->wlan.DeleteProfile) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];
    if (row.profile_name.empty()) {
        SetWindowTextW(st->lbl_status, L"Selected network has no saved profile to forget.");
        return;
    }
    HANDLE client = nullptr;
    if (st->wlan.open_compat(&client) == ERROR_SUCCESS) {
        DWORD rc = st->wlan.DeleteProfile(client, &row.iface_guid, row.profile_name.c_str(), nullptr);
        st->wlan.CloseHandle(client, nullptr);
        SetWindowTextW(st->lbl_status,
            rc == ERROR_SUCCESS ? (L"Forgot saved profile: " + row.profile_name).c_str()
                                : (L"WlanDeleteProfile failed (error " + std::to_wstring(rc) + L").").c_str());
    }
}

void disconnect_selected(WifiState* st) {
    int sel = ListView_GetNextItem(st->lv_wifi, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size()) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];
    if (st->wlan_ok && st->wlan.Disconnect && row.has_guid) {
        HANDLE client = nullptr;
        if (st->wlan.open_compat(&client) == ERROR_SUCCESS) {
            st->wlan.Disconnect(client, &row.iface_guid, nullptr);
            st->wlan.CloseHandle(client, nullptr);
            SetWindowTextW(st->lbl_status, L"Disconnected wireless adapter.");
            return;
        }
    }
    std::string out;
    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
    run_hidden_command_capture(L"\"" + netsh + L"\" wlan disconnect", out, 4000);
    SetWindowTextW(st->lbl_status, L"Disconnected wireless adapter via netsh.");
}

void apply_wifi_view_mode(WifiState* st, HWND hwnd) {
    const int y0 = kProHeaderH;
    for (HWND h : st->adv_ctrls) ShowWindow(h, st->simple_mode ? SW_HIDE : SW_SHOW);

    if (st->simple_mode) {
        SetWindowTextW(st->lbl_wifi, L"Available Wi-Fi Networks (double-click any network to connect):");
        SetWindowPos(st->lv_wifi, nullptr, 14, y0 + 34, 712, 376, SWP_NOZORDER | SWP_NOACTIVATE);

        SetWindowTextW(st->btn_scan, L"Scan Wi-Fi");
        SetWindowTextW(st->btn_conn, L"Connect");
        SetWindowTextW(st->btn_loc,  L"Fix Win11 Wi-Fi Scan");
        SetWindowTextW(st->btn_mode, L"Advanced >>");

        SetWindowPos(st->btn_scan, nullptr, 14,  y0 + 422, 118, 30, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_conn, nullptr, 140, y0 + 422, 102, 30, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_disc, nullptr, 250, y0 + 422, 102, 30, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_loc,  nullptr, 360, y0 + 422, 174, 30, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_mode, nullptr, 586, y0 + 422, 140, 30, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->lbl_status, nullptr, 14, y0 + 464, 712, 24, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->lbl_wifi, L"Available Wi-Fi Networks (WLANAPI + Saved Profiles + Automatic netsh Fallback):");
        SetWindowPos(st->lv_wifi, nullptr, 14, y0 + 34, 712, 195, SWP_NOZORDER | SWP_NOACTIVATE);

        SetWindowTextW(st->btn_scan, L"Scan / Refresh");
        SetWindowTextW(st->btn_conn, L"Connect...");
        SetWindowTextW(st->btn_loc,  L"Fix Win11 Location Scan");
        SetWindowTextW(st->btn_mode, L"Simple View <<");

        SetWindowPos(st->btn_scan, nullptr, 14,  y0 + 236, 112, 27, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_conn, nullptr, 132, y0 + 236, 94,  27, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_disc, nullptr, 232, y0 + 236, 94,  27, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_loc,  nullptr, 562, y0 + 236, 164, 27, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_mode, nullptr, 626, y0 + 269, 100, 26, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->lbl_status, nullptr, 14, y0 + 474, 712, 24, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

LRESULT CALLBACK wifi_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<WifiState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<WifiState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            apply_app_icon(st->hInst, hwnd);
            st->wlan_ok = st->wlan.load();

            st->lbl_wifi = CreateWindowExW(0, L"STATIC", L"Available Wi-Fi Networks (WLANAPI + Saved Profiles + Automatic netsh Fallback):",
                            WS_CHILD | WS_VISIBLE, 14, 12, 660, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_wifi = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 34, 712, 195, hwnd, reinterpret_cast<HMENU>(ID_LV_WIFI), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_wifi, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_wifi, 0, L"SSID", 250);
            lv_add_column(st->lv_wifi, 1, L"Signal", 68);
            lv_add_column(st->lv_wifi, 2, L"Security", 155);
            lv_add_column(st->lv_wifi, 3, L"Status", 215);

            // Row 1 buttons: Wi-Fi actions
            st->btn_scan = CreateWindowExW(0, L"BUTTON", L"Scan / Refresh",       WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 14, 236, 112, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_SCAN), st->hInst, nullptr);
            st->btn_conn = CreateWindowExW(0, L"BUTTON", L"Connect...",           WS_CHILD | WS_VISIBLE, 132, 236, 94, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_CONNECT), st->hInst, nullptr);
            st->btn_disc = CreateWindowExW(0, L"BUTTON", L"Disconnect",           WS_CHILD | WS_VISIBLE, 232, 236, 94, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_DISCONNECT), st->hInst, nullptr);
            HWND b_new  = CreateWindowExW(0, L"BUTTON", L"New / Hidden SSID...", WS_CHILD | WS_VISIBLE, 332, 236, 142, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_NEW_PROFILE), st->hInst, nullptr);
            HWND b_fgt  = CreateWindowExW(0, L"BUTTON", L"Forget",               WS_CHILD | WS_VISIBLE, 480, 236, 76, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_FORGET), st->hInst, nullptr);
            st->btn_loc  = CreateWindowExW(0, L"BUTTON", L"Fix Win11 Location Scan", WS_CHILD | WS_VISIBLE, 562, 236, 164, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_FIX_LOC), st->hInst, nullptr);

            // Row 2 buttons: Classic CPL shortcuts + Mode toggle
            HWND b_ncpa  = CreateWindowExW(0, L"BUTTON", L"Network Adapters (ncpa.cpl)", WS_CHILD | WS_VISIBLE, 14, 269, 200, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_NCPA), st->hInst, nullptr);
            HWND b_proxy = CreateWindowExW(0, L"BUTTON", L"Internet Proxy (inetcpl.cpl)", WS_CHILD | WS_VISIBLE, 222, 269, 200, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_PROXY), st->hInst, nullptr);
            HWND b_vpn   = CreateWindowExW(0, L"BUTTON", L"VPN / Dial-up (rasphone)", WS_CHILD | WS_VISIBLE, 430, 269, 190, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_VPN), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>", WS_CHILD | WS_VISIBLE, 626, 269, 100, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_MODE_TOGGLE), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->btn_scan, L"Trigger a live Wi-Fi radio scan and refresh nearby SSIDs.");
            add_tooltip(tip, hwnd, st->btn_conn, L"Connect to the selected Wi-Fi network. Prompts for WPA2/WPA3 password if not saved yet.");
            add_tooltip(tip, hwnd, st->btn_disc, L"Disconnect from the active Wi-Fi network on this adapter.");
            add_tooltip(tip, hwnd, b_new,   L"Manually enter a Wi-Fi name (SSID), security mode (Open/WPA2/WPA3), and password — works for hidden networks too.");
            add_tooltip(tip, hwnd, b_fgt,   L"Delete the saved Windows Wi-Fi profile and password for the selected network.");
            add_tooltip(tip, hwnd, st->btn_loc, L"Windows 11 24H2+ blocks Wi-Fi network lists unless Desktop Location consent is Allowed. Click here to enable it and re-scan!");
            add_tooltip(tip, hwnd, b_ncpa,  L"Open classic Network Connections (ncpa.cpl) to edit static IP/DNS or enable/disable adapters.");
            add_tooltip(tip, hwnd, b_proxy, L"Open classic Internet Properties -> Connections tab to configure proxy servers.");
            add_tooltip(tip, hwnd, b_vpn,   L"Open the classic Windows VPN & Dial-up Phonebook (rasphone.exe).");
            add_tooltip(tip, hwnd, st->btn_mode, L"Toggle between Beginner Simple View and Advanced Network Tools (Hidden SSID, Forget, ncpa.cpl, Proxy, VPN & IPv4 adapters).");

            HWND lbl_ad = CreateWindowExW(0, L"STATIC", L"Network Interfaces && IPv4 Addresses (IPHLPAPI):",
                            WS_CHILD | WS_VISIBLE, 14, 304, 420, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_adapters = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                14, 326, 712, 140, hwnd, reinterpret_cast<HMENU>(ID_LV_ADAPTERS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_adapters, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_adapters, 0, L"Adapter", 170);
            lv_add_column(st->lv_adapters, 1, L"Hardware Description", 290);
            lv_add_column(st->lv_adapters, 2, L"Link", 100);
            lv_add_column(st->lv_adapters, 3, L"IPv4 Address", 130);

            st->adv_ctrls = {b_new, b_fgt, b_ncpa, b_proxy, b_vpn, lbl_ad, st->lv_adapters};

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Scanning Wi-Fi networks...",
                WS_CHILD | WS_VISIBLE, 14, 474, 712, 24, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->simple_mode = cfg.simple_mode;
            apply_window_theme(hwnd, cfg.theme_mode);
            // Trigger active scan on open so fresh networks populate automatically
            refresh_wifi(st, true);
            refresh_adapters(st);
            return 0;
        }

        case WM_WIFI_APPLY_MODE:
            apply_wifi_view_mode(st, hwnd);
            return 0;

        case WM_TIMER:
            if (wp == kTimerPostScan) {
                KillTimer(hwnd, kTimerPostScan);
                refresh_wifi(st, false);
            }
            return 0;

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_LV_WIFI && nm->code == NM_DBLCLK) {
                connect_selected(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_BTN_SCAN:       refresh_wifi(st, true); refresh_adapters(st); break;
                case ID_BTN_CONNECT:    connect_selected(st, hwnd); break;
                case ID_BTN_DISCONNECT: disconnect_selected(st); refresh_wifi(st, false); break;
                case ID_BTN_FIX_LOC:    enable_win11_location_for_wifi(hwnd, st); break;
                case ID_BTN_MODE_TOGGLE:
                    st->simple_mode = !st->simple_mode;
                    apply_wifi_view_mode(st, hwnd);
                    break;
                case ID_BTN_NEW_PROFILE:
                    if (st->has_primary_guid) {
                        create_and_connect_profile(st, hwnd, st->primary_guid, L"", true, false);
                        refresh_wifi(st, false);
                    } else {
                        SetWindowTextW(st->lbl_status, L"No Wi-Fi adapter available.");
                    }
                    break;
                case ID_BTN_FORGET:     forget_selected(st); refresh_wifi(st, false); break;
                case ID_BTN_NCPA:       launch_shell_command(L"control.exe ncpa.cpl"); break;
                case ID_BTN_PROXY:      launch_shell_command(L"control.exe inetcpl.cpl,,4"); break;
                case ID_BTN_VPN:        launch_shell_command(L"rasphone.exe"); break;
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, kTimerPostScan);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool prompt_wifi_profile_dialog(HINSTANCE hInst, HWND parent,
                                const std::wstring& default_ssid,
                                bool default_secured,
                                bool default_wpa3,
                                std::wstring& out_ssid,
                                std::wstring& out_passphrase,
                                int& out_sec_type,
                                bool& out_auto_connect,
                                bool& out_hidden) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wifi_dlg_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_WifiProfileDlg";
    RegisterClassExW(&wc);

    WifiDlgState st;
    st.hInst = hInst;
    st.init_ssid = default_ssid;
    st.init_sec = !default_secured ? 0 : (default_wpa3 ? 2 : 1);

    if (parent) EnableWindow(parent, FALSE);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        wc.lpszClassName, L"Connect to Wi-Fi — Create WLAN Profile",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 382, 310, parent, nullptr, hInst, &st);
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
    out_ssid = st.res_ssid;
    out_passphrase = st.res_pass;
    out_sec_type = st.res_sec;
    out_auto_connect = st.res_auto;
    out_hidden = st.res_hidden;
    return true;
}

int run_applet_wifi(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wifi_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_WifiApplet";
    RegisterClassExW(&wc);

    WifiState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Wi-Fi & Network Manager",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 756, 546, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Wi-Fi & Network Manager",
        L"Scan WLAN networks, fix Win11 Location blocks, manage WPA2/WPA3 profiles & adapters",
        false);
    SendMessageW(hwnd, WM_WIFI_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
