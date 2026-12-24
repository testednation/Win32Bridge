#ifdef _WIN32

#include "w32b/applets.h"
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

enum WifiCtrl {
    ID_LV_WIFI = 1001,
    ID_LV_ADAPTERS = 1002,
    ID_BTN_SCAN = 1003,
    ID_BTN_CONNECT = 1004,
    ID_BTN_DISCONNECT = 1005,
    ID_BTN_NCPA = 1006,
    ID_BTN_PROXY = 1007,
    ID_BTN_VPN = 1008,
    ID_LBL_STATUS = 1009,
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
};

struct WifiState {
    HINSTANCE hInst = nullptr;
    HWND lv_wifi = nullptr;
    HWND lv_adapters = nullptr;
    HWND lbl_status = nullptr;
    WlanApi wlan;
    bool wlan_ok = false;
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
                char ipbuf[64] = {};
                if (InetNtopA(AF_INET, &sin->sin_addr, ipbuf, sizeof(ipbuf))) {
                    ip_str = utf8_to_wide(ipbuf);
                    break;
                }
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

void connect_selected(WifiState* st, HWND hwnd) {
    int sel = ListView_GetNextItem(st->lv_wifi, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size() || !st->wlan_ok || !st->wlan.Connect) return;
    const NetRow& row = st->rows[static_cast<size_t>(sel)];
    if (row.profile_name.empty()) {
        MessageBoxW(hwnd,
            L"This network has no saved Windows WLAN profile yet.\n"
            L"Use an existing saved profile or add a profile via 'netsh wlan add profile'.",
            L"Wi-Fi Connect", MB_OK | MB_ICONINFORMATION);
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

            CreateWindowExW(0, L"STATIC", L"Available Wi-Fi Networks (Native WLANAPI):",
                            WS_CHILD | WS_VISIBLE, 14, 12, 420, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_wifi = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 34, 672, 200, hwnd, reinterpret_cast<HMENU>(ID_LV_WIFI), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_wifi, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_wifi, 0, L"SSID", 250);
            lv_add_column(st->lv_wifi, 1, L"Signal", 80);
            lv_add_column(st->lv_wifi, 2, L"Security", 160);
            lv_add_column(st->lv_wifi, 3, L"Status", 160);

            CreateWindowExW(0, L"BUTTON", L"Scan / Refresh", WS_CHILD | WS_VISIBLE, 14, 242, 110, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_SCAN), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Connect",        WS_CHILD | WS_VISIBLE, 132, 242, 95, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_CONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Disconnect",     WS_CHILD | WS_VISIBLE, 235, 242, 95, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_DISCONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Adapters (ncpa.cpl)", WS_CHILD | WS_VISIBLE, 360, 242, 135, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_NCPA), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Proxy",          WS_CHILD | WS_VISIBLE, 503, 242, 85, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_PROXY), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"VPN",            WS_CHILD | WS_VISIBLE, 596, 242, 90, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_VPN), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Network Interfaces & IPv4 Addresses (IPHLPAPI):",
                            WS_CHILD | WS_VISIBLE, 14, 282, 420, 20, hwnd, nullptr, st->hInst, nullptr);
            st->lv_adapters = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                14, 304, 672, 145, hwnd, reinterpret_cast<HMENU>(ID_LV_ADAPTERS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_adapters, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_adapters, 0, L"Adapter", 160);
            lv_add_column(st->lv_adapters, 1, L"Hardware Description", 260);
            lv_add_column(st->lv_adapters, 2, L"Link", 100);
            lv_add_column(st->lv_adapters, 3, L"IPv4 Address", 130);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 458, 672, 20, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            refresh_wifi(st, false);
            refresh_adapters(st);
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_BTN_SCAN:       refresh_wifi(st, true); refresh_adapters(st); break;
                case ID_BTN_CONNECT:    connect_selected(st, hwnd); break;
                case ID_BTN_DISCONNECT: disconnect_selected(st); refresh_wifi(st, false); break;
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
        CW_USEDEFAULT, CW_USEDEFAULT, 716, 526, nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
