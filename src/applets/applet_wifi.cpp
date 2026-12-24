#ifdef _WIN32

#include "w32b/applets.h"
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
};

struct WlanApi {
    HMODULE mod = nullptr;
    decltype(&WlanOpenHandle) OpenHandle = nullptr;
    decltype(&WlanCloseHandle) CloseHandle = nullptr;
    decltype(&WlanEnumInterfaces) EnumInterfaces = nullptr;
    decltype(&WlanScan) Scan = nullptr;
    decltype(&WlanGetAvailableNetworkList) GetAvailableNetworkList = nullptr;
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
        Connect = reinterpret_cast<decltype(&WlanConnect)>(GetProcAddress(mod, "WlanConnect"));
        Disconnect = reinterpret_cast<decltype(&WlanDisconnect)>(GetProcAddress(mod, "WlanDisconnect"));
        SetProfile = reinterpret_cast<decltype(&WlanSetProfile)>(GetProcAddress(mod, "WlanSetProfile"));
        DeleteProfile = reinterpret_cast<decltype(&WlanDeleteProfile)>(GetProcAddress(mod, "WlanDeleteProfile"));
        FreeMemory = reinterpret_cast<decltype(&WlanFreeMemory)>(GetProcAddress(mod, "WlanFreeMemory"));
        return OpenHandle && CloseHandle && EnumInterfaces && GetAvailableNetworkList && FreeMemory;
    }

    ~WlanApi() {
        if (mod) FreeLibrary(mod);
    }
};

struct NetRow {
    GUID iface_guid = {};
    std::wstring ssid;
    std::wstring profile_name;
    DWORD signal = 0;
    bool connected = false;
    bool security = false;
    bool wpa3 = false;
};

struct WifiState {
    HINSTANCE hInst = nullptr;
    HWND lv_wifi = nullptr;
    HWND lv_adapters = nullptr;
    HWND lbl_status = nullptr;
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

void refresh_wifi(WifiState* st, bool trigger_scan) {
    ListView_DeleteAllItems(st->lv_wifi);
    st->rows.clear();
    st->has_primary_guid = false;

    if (!st->wlan_ok) {
        SetWindowTextW(st->lbl_status, L"WLAN AutoConfig (wlanapi.dll) is unavailable on this machine.");
        return;
    }

    DWORD neg_ver = 0;
    HANDLE client = nullptr;
    if (st->wlan.OpenHandle(2, nullptr, &neg_ver, &client) != ERROR_SUCCESS) {
        SetWindowTextW(st->lbl_status, L"WLAN AutoConfig service (WlanSvc) is stopped or no Wi-Fi adapter found.");
        return;
    }

    PWLAN_INTERFACE_INFO_LIST if_list = nullptr;
    if (st->wlan.EnumInterfaces(client, nullptr, &if_list) == ERROR_SUCCESS && if_list) {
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
            if (st->wlan.GetAvailableNetworkList(client, &info.InterfaceGuid, 0, nullptr, &net_list) == ERROR_SUCCESS && net_list) {
                for (DWORD n = 0; n < net_list->dwNumberOfItems; ++n) {
                    const WLAN_AVAILABLE_NETWORK& net = net_list->Network[n];
                    if (net.dot11Ssid.uSSIDLength == 0) continue;
                    std::string ssid_utf8(reinterpret_cast<const char*>(net.dot11Ssid.ucSSID),
                                          net.dot11Ssid.uSSIDLength);
                    NetRow row;
                    row.iface_guid = info.InterfaceGuid;
                    row.ssid = utf8_to_wide(ssid_utf8);
                    row.profile_name = net.strProfileName;
                    row.signal = net.wlanSignalQuality;
                    row.connected = (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
                    row.security = net.bSecurityEnabled != FALSE;
                    row.wpa3 = (net.dot11DefaultAuthAlgorithm >= 8); // DOT11_AUTH_ALGO_WPA3 / WPA3_SAE

                    size_t idx = st->rows.size();
                    st->rows.push_back(row);

                    lv_add_row(st->lv_wifi, {
                        row.ssid,
                        std::to_wstring(row.signal) + L"%",
                        row.security ? auth_name(net.dot11DefaultAuthAlgorithm) : L"Open",
                        row.connected ? L"Connected" : (row.profile_name.empty() ? L"Available" : L"Saved Profile")
                    }, static_cast<LPARAM>(idx));
                }
                st->wlan.FreeMemory(net_list);
            }
        }
        std::wstring msg = L"Found " + std::to_wstring(st->rows.size()) + L" wireless networks across " +
                           std::to_wstring(if_list->dwNumberOfItems) + L" Wi-Fi adapter(s).";
        SetWindowTextW(st->lbl_status, msg.c_str());
        st->wlan.FreeMemory(if_list);
    }

    st->wlan.CloseHandle(client, nullptr);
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

    DWORD neg_ver = 0;
    HANDLE client = nullptr;
    if (st->wlan.OpenHandle(2, nullptr, &neg_ver, &client) != ERROR_SUCCESS) return false;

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
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size() || !st->wlan_ok || !st->wlan.Connect) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];
    if (row.profile_name.empty()) {
        create_and_connect_profile(st, hwnd, row.iface_guid, row.ssid, row.security, row.wpa3);
        return;
    }

    DWORD neg_ver = 0;
    HANDLE client = nullptr;
    if (st->wlan.OpenHandle(2, nullptr, &neg_ver, &client) == ERROR_SUCCESS) {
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
    DWORD neg_ver = 0;
    HANDLE client = nullptr;
    if (st->wlan.OpenHandle(2, nullptr, &neg_ver, &client) == ERROR_SUCCESS) {
        DWORD rc = st->wlan.DeleteProfile(client, &row.iface_guid, row.profile_name.c_str(), nullptr);
        st->wlan.CloseHandle(client, nullptr);
        SetWindowTextW(st->lbl_status,
            rc == ERROR_SUCCESS ? (L"Forgot saved profile: " + row.profile_name).c_str()
                                : (L"WlanDeleteProfile failed (error " + std::to_wstring(rc) + L").").c_str());
    }
}

void disconnect_selected(WifiState* st) {
    int sel = ListView_GetNextItem(st->lv_wifi, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size() || !st->wlan_ok || !st->wlan.Disconnect) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];
    DWORD neg_ver = 0;
    HANDLE client = nullptr;
    if (st->wlan.OpenHandle(2, nullptr, &neg_ver, &client) == ERROR_SUCCESS) {
        st->wlan.Disconnect(client, &row.iface_guid, nullptr);
        st->wlan.CloseHandle(client, nullptr);
        SetWindowTextW(st->lbl_status, L"Disconnected wireless adapter.");
    }
}

LRESULT CALLBACK wifi_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<WifiState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<WifiState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->wlan_ok = st->wlan.load();

            CreateWindowExW(0, L"STATIC", L"Available Wi-Fi Networks (Native WLANAPI + WPA2/WPA3 XML Profile Creator):",
                            WS_CHILD | WS_VISIBLE, 14, 12, 560, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_wifi = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 34, 692, 195, hwnd, reinterpret_cast<HMENU>(ID_LV_WIFI), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_wifi, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_wifi, 0, L"SSID", 260);
            lv_add_column(st->lv_wifi, 1, L"Signal", 80);
            lv_add_column(st->lv_wifi, 2, L"Security", 165);
            lv_add_column(st->lv_wifi, 3, L"Status", 165);

            // Row 1 buttons: Wi-Fi actions
            HWND b_scan = CreateWindowExW(0, L"BUTTON", L"Scan / Refresh",   WS_CHILD | WS_VISIBLE, 14, 236, 110, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_SCAN), st->hInst, nullptr);
            HWND b_conn = CreateWindowExW(0, L"BUTTON", L"Connect...",       WS_CHILD | WS_VISIBLE, 130, 236, 95, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_CONNECT), st->hInst, nullptr);
            HWND b_disc = CreateWindowExW(0, L"BUTTON", L"Disconnect",       WS_CHILD | WS_VISIBLE, 231, 236, 95, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_DISCONNECT), st->hInst, nullptr);
            HWND b_new  = CreateWindowExW(0, L"BUTTON", L"New / Hidden SSID...", WS_CHILD | WS_VISIBLE, 332, 236, 142, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_NEW_PROFILE), st->hInst, nullptr);
            HWND b_fgt  = CreateWindowExW(0, L"BUTTON", L"Forget Profile",   WS_CHILD | WS_VISIBLE, 480, 236, 110, 27, hwnd, reinterpret_cast<HMENU>(ID_BTN_FORGET), st->hInst, nullptr);

            // Row 2 buttons: Classic CPL shortcuts
            HWND b_ncpa  = CreateWindowExW(0, L"BUTTON", L"Network Adapters (ncpa.cpl)", WS_CHILD | WS_VISIBLE, 14, 269, 190, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_NCPA), st->hInst, nullptr);
            HWND b_proxy = CreateWindowExW(0, L"BUTTON", L"Internet Proxy (inetcpl.cpl)", WS_CHILD | WS_VISIBLE, 212, 269, 190, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_PROXY), st->hInst, nullptr);
            HWND b_vpn   = CreateWindowExW(0, L"BUTTON", L"VPN / Dial-up (rasphone)", WS_CHILD | WS_VISIBLE, 410, 269, 180, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_VPN), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_scan,  L"Re-scan nearby Wi-Fi networks and refresh your IPv4 adapter addresses.");
            add_tooltip(tip, hwnd, b_conn,  L"Connect to the selected Wi-Fi network. If not saved yet, prompts for WPA2/WPA3 password.");
            add_tooltip(tip, hwnd, b_disc,  L"Disconnect from the active Wi-Fi network on this adapter.");
            add_tooltip(tip, hwnd, b_new,   L"Manually enter a Wi-Fi name (SSID), security mode (Open/WPA2/WPA3), and password — works for hidden networks too.");
            add_tooltip(tip, hwnd, b_fgt,   L"Delete the saved Windows Wi-Fi profile and password for the selected network.");
            add_tooltip(tip, hwnd, b_ncpa,  L"Open classic Network Connections (ncpa.cpl) to edit static IP/DNS or enable/disable adapters.");
            add_tooltip(tip, hwnd, b_proxy, L"Open classic Internet Properties -> Connections tab to configure proxy servers.");
            add_tooltip(tip, hwnd, b_vpn,   L"Open the classic Windows VPN & Dial-up Phonebook (rasphone.exe).");

            CreateWindowExW(0, L"STATIC", L"Network Interfaces && IPv4 Addresses (IPHLPAPI):",
                            WS_CHILD | WS_VISIBLE, 14, 304, 420, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_adapters = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                14, 326, 692, 140, hwnd, reinterpret_cast<HMENU>(ID_LV_ADAPTERS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_adapters, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_adapters, 0, L"Adapter", 165);
            lv_add_column(st->lv_adapters, 1, L"Hardware Description", 275);
            lv_add_column(st->lv_adapters, 2, L"Link", 100);
            lv_add_column(st->lv_adapters, 3, L"IPv4 Address", 130);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 474, 692, 20, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            refresh_wifi(st, false);
            refresh_adapters(st);
            return 0;
        }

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
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_WifiApplet";
    RegisterClassExW(&wc);

    WifiState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Wi-Fi & Network Manager",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 736, 542, nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
