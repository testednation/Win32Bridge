#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/wifi_xml.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <wlanapi.h>
#ifndef WLAN_AVAILABLE_NETWORK_CONNECTED
#define WLAN_AVAILABLE_NETWORK_CONNECTED 0x00000001
#endif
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
};

struct FlyoutNet {
    GUID guid = {};
    std::wstring ssid;
    std::wstring profile;
    DWORD signal = 0;
    bool connected = false;
    bool secured = false;
    bool wpa3 = false;
};

struct NetFlyoutState {
    HINSTANCE hInst = nullptr;
    HWND list = nullptr;
    HMODULE wlan_mod = nullptr;
    bool in_modal_dialog = false;
    std::vector<FlyoutNet> nets;

    ~NetFlyoutState() {
        if (wlan_mod) FreeLibrary(wlan_mod);
    }
};

void load_networks(NetFlyoutState* st) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->nets.clear();

    if (!st->wlan_mod) st->wlan_mod = LoadLibraryW(L"wlanapi.dll");
    if (!st->wlan_mod) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(No Wi-Fi / wlanapi.dll)"));
        return;
    }

    auto pOpen = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(st->wlan_mod, "WlanOpenHandle"));
    auto pClose = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(st->wlan_mod, "WlanCloseHandle"));
    auto pEnum = reinterpret_cast<decltype(&WlanEnumInterfaces)>(GetProcAddress(st->wlan_mod, "WlanEnumInterfaces"));
    auto pList = reinterpret_cast<decltype(&WlanGetAvailableNetworkList)>(GetProcAddress(st->wlan_mod, "WlanGetAvailableNetworkList"));
    auto pFree = reinterpret_cast<decltype(&WlanFreeMemory)>(GetProcAddress(st->wlan_mod, "WlanFreeMemory"));
    if (!pOpen || !pClose || !pEnum || !pList || !pFree) return;

    DWORD ver = 0;
    HANDLE client = nullptr;
    if (pOpen(2, nullptr, &ver, &client) != ERROR_SUCCESS) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(WLAN service stopped)"));
        return;
    }

    PWLAN_INTERFACE_INFO_LIST ifs = nullptr;
    if (pEnum(client, nullptr, &ifs) == ERROR_SUCCESS && ifs) {
        for (DWORD i = 0; i < ifs->dwNumberOfItems; ++i) {
            PWLAN_AVAILABLE_NETWORK_LIST nl = nullptr;
            if (pList(client, &ifs->InterfaceInfo[i].InterfaceGuid, 0, nullptr, &nl) == ERROR_SUCCESS && nl) {
                for (DWORD n = 0; n < nl->dwNumberOfItems; ++n) {
                    const auto& net = nl->Network[n];
                    if (net.dot11Ssid.uSSIDLength == 0) continue;
                    std::string ssid_utf8(reinterpret_cast<const char*>(net.dot11Ssid.ucSSID), net.dot11Ssid.uSSIDLength);
                    FlyoutNet fn;
                    fn.guid = ifs->InterfaceInfo[i].InterfaceGuid;
                    fn.ssid = utf8_to_wide(ssid_utf8);
                    fn.profile = net.strProfileName;
                    fn.signal = net.wlanSignalQuality;
                    fn.connected = (net.dwFlags & WLAN_AVAILABLE_NETWORK_CONNECTED) != 0;
                    fn.secured = net.bSecurityEnabled != FALSE;
                    fn.wpa3 = (net.dot11DefaultAuthAlgorithm >= 8);
                    st->nets.push_back(fn);

                    std::wstring row = (fn.connected ? L"[*] " : L"    ") + fn.ssid +
                                       L"   (" + std::to_wstring(fn.signal) + L"%" +
                                       (fn.secured ? L", Secured)" : L", Open)");
                    SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
                }
                pFree(nl);
            }
        }
        pFree(ifs);
    }
    pClose(client, nullptr);

    if (st->nets.empty()) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"No wireless networks detected."));
    }
}

void connect_flyout_selected(NetFlyoutState* st, HWND hwnd) {
    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || static_cast<size_t>(sel) >= st->nets.size() || !st->wlan_mod) return;

    const auto& n = st->nets[static_cast<size_t>(sel)];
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
    if (pOpen(2, nullptr, &ver, &c) == ERROR_SUCCESS) {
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
    load_networks(st);
}

LRESULT CALLBACK nf_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<NetFlyoutState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<NetFlyoutState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND title = CreateWindowExW(0, L"STATIC", L"Available Networks (Win32 Flyout)",
                WS_CHILD | WS_VISIBLE, 12, 10, 260, 20, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                302, 6, 26, 22, hwnd, reinterpret_cast<HMENU>(ID_NF_CLOSE), st->hInst, nullptr);

            st->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                12, 36, 316, 224, hwnd, reinterpret_cast<HMENU>(ID_NF_LIST), st->hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Connect", WS_CHILD | WS_VISIBLE,
                12, 270, 96, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_CONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Disconnect", WS_CHILD | WS_VISIBLE,
                114, 270, 96, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_DISCONNECT), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Full Settings", WS_CHILD | WS_VISIBLE,
                216, 270, 112, 28, hwnd, reinterpret_cast<HMENU>(ID_NF_SETTINGS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            load_networks(st);
            return 0;
        }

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
                case ID_NF_SETTINGS:
                    launch_sibling_exe(L"Win32Bridge.exe", L"--applet wifi");
                    DestroyWindow(hwnd);
                    break;
                case ID_NF_CONNECT:
                    connect_flyout_selected(st, hwnd);
                    break;
                case ID_NF_DISCONNECT: {
                    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
                    if (sel >= 0 && static_cast<size_t>(sel) < st->nets.size() && st->wlan_mod) {
                        auto pOpen = reinterpret_cast<decltype(&WlanOpenHandle)>(GetProcAddress(st->wlan_mod, "WlanOpenHandle"));
                        auto pDisc = reinterpret_cast<decltype(&WlanDisconnect)>(GetProcAddress(st->wlan_mod, "WlanDisconnect"));
                        auto pClose = reinterpret_cast<decltype(&WlanCloseHandle)>(GetProcAddress(st->wlan_mod, "WlanCloseHandle"));
                        if (pOpen && pDisc && pClose) {
                            DWORD ver = 0;
                            HANDLE c = nullptr;
                            if (pOpen(2, nullptr, &ver, &c) == ERROR_SUCCESS) {
                                pDisc(c, &st->nets[static_cast<size_t>(sel)].guid, nullptr);
                                pClose(c, nullptr);
                            }
                        }
                        load_networks(st);
                    }
                    break;
                }
            }
            return 0;

        case WM_DESTROY:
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
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_NetFlyout";
    RegisterClassExW(&wc);

    NetFlyoutState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Available Networks",
        WS_POPUP | WS_BORDER,
        0, 0, 340, 312, nullptr, nullptr, hInst, &st);
    position_bottom_right_flyout(hwnd, 340, 312);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
