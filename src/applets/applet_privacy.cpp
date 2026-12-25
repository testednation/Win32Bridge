#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum PrivCtrl {
    ID_LV_PRIV = 5001,
    ID_BTN_APPLY = 5002,
    ID_BTN_DENY_ALL = 5003,
    ID_BTN_REFRESH = 5004,
    ID_CHK_AD_ID = 5005,
    ID_LBL_STATUS = 5006,
};

struct ConsentCapability {
    const wchar_t* reg_name;
    const wchar_t* label;
    const wchar_t* description;
};

static const ConsentCapability kCapabilities[] = {
    {L"webcam",                L"Camera (Webcam)",         L"Allow apps to access the camera"},
    {L"microphone",            L"Microphone",              L"Allow apps to access the microphone"},
    {L"location",              L"Location",                L"Allow apps to access device location"},
    {L"contacts",              L"Contacts",                L"Allow apps to read Contacts"},
    {L"appointments",          L"Calendar",                L"Allow apps to read Calendar appointments"},
    {L"email",                 L"Email",                   L"Allow apps to access Email"},
    {L"phoneCall",             L"Phone Calls",             L"Allow apps to make phone calls"},
    {L"phoneCallHistory",      L"Call History",            L"Allow apps to read call history"},
    {L"chat",                  L"Messaging",               L"Allow apps to read/send messages"},
    {L"userNotificationListener", L"Notifications",        L"Allow apps to read user notifications"},
    {L"userAccountInformation",L"Account Information",     L"Allow apps to read name & picture"},
    {L"radios",                L"Radios",                  L"Allow apps to control Bluetooth/Wi-Fi radios"},
    {L"bluetoothSync",         L"Other Devices",           L"Allow background sync with unpaired devices"},
    {L"appDiagnostics",        L"App Diagnostics",         L"Allow apps to read diagnostics of other apps"},
    {L"documentsLibrary",      L"Documents Library",       L"Allow apps to access Documents folder"},
    {L"picturesLibrary",       L"Pictures Library",        L"Allow apps to access Pictures folder"},
    {L"videosLibrary",         L"Videos Library",          L"Allow apps to access Videos folder"},
    {L"broadFileSystemAccess", L"Broad File System",       L"Allow UWP apps broad filesystem access"},
};

static const wchar_t* kConsentBase =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\";

struct PrivacyState {
    HINSTANCE hInst = nullptr;
    HWND lv = nullptr;
    HWND chk_ad = nullptr;
    HWND lbl_status = nullptr;
};

bool read_consent_allowed(const wchar_t* cap) {
    HKEY hk = nullptr;
    std::wstring path = std::wstring(kConsentBase) + cap;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return true; // Default Windows state when absent
    }
    wchar_t val[64] = {};
    DWORD cb = sizeof(val);
    DWORD type = 0;
    bool allowed = true;
    if (RegQueryValueExW(hk, L"Value", nullptr, &type, reinterpret_cast<LPBYTE>(val), &cb) == ERROR_SUCCESS &&
        type == REG_SZ) {
        allowed = (_wcsicmp(val, L"Deny") != 0);
    }
    RegCloseKey(hk);
    return allowed;
}

bool write_consent_allowed(const wchar_t* cap, bool allow) {
    HKEY hk = nullptr;
    std::wstring path = std::wstring(kConsentBase) + cap;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const wchar_t* str = allow ? L"Allow" : L"Deny";
    DWORD cb = static_cast<DWORD>((wcslen(str) + 1) * sizeof(wchar_t));
    bool ok = RegSetValueExW(hk, L"Value", 0, REG_SZ, reinterpret_cast<const BYTE*>(str), cb) == ERROR_SUCCESS;
    RegCloseKey(hk);
    return ok;
}

bool read_ad_id_enabled() {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo", 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return false;
    }
    DWORD v = 0, cb = sizeof(v);
    RegQueryValueExW(hk, L"Enabled", nullptr, nullptr, reinterpret_cast<LPBYTE>(&v), &cb);
    RegCloseKey(hk);
    return v != 0;
}

void write_ad_id_enabled(bool enabled) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo",
                        0, nullptr, 0, KEY_WRITE, nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        DWORD v = enabled ? 1 : 0;
        RegSetValueExW(hk, L"Enabled", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v));
        RegCloseKey(hk);
    }
}

void reload_privacy(PrivacyState* st) {
    ListView_DeleteAllItems(st->lv);
    const int n = static_cast<int>(sizeof(kCapabilities) / sizeof(kCapabilities[0]));
    for (int i = 0; i < n; ++i) {
        bool allow = read_consent_allowed(kCapabilities[i].reg_name);
        int row = lv_add_row(st->lv, {
            kCapabilities[i].label,
            allow ? L"Allow" : L"Deny",
            kCapabilities[i].description
        });
        ListView_SetCheckState(st->lv, row, allow ? TRUE : FALSE);
    }
    SendMessageW(st->chk_ad, BM_SETCHECK, read_ad_id_enabled() ? BST_CHECKED : BST_UNCHECKED, 0);
}

LRESULT CALLBACK privacy_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PrivacyState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<PrivacyState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC",
                L"Checked = Allow, Unchecked = Deny (Direct HKCU CapabilityAccessManager\\ConsentStore):",
                WS_CHILD | WS_VISIBLE, 14, 12, 620, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL,
                14, 36, 632, 315, hwnd, reinterpret_cast<HMENU>(ID_LV_PRIV), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Capability", 180);
            lv_add_column(st->lv, 1, L"Policy", 85);
            lv_add_column(st->lv, 2, L"Description", 345);

            st->chk_ad = CreateWindowExW(0, L"BUTTON", L"Allow Windows Advertising ID (HKCU AdvertisingInfo\\Enabled)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                14, 360, 440, 22, hwnd, reinterpret_cast<HMENU>(ID_CHK_AD_ID), st->hInst, nullptr);

            HWND b_app = CreateWindowExW(0, L"BUTTON", L"Apply Changes",     WS_CHILD | WS_VISIBLE, 14, 390, 130, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_APPLY), st->hInst, nullptr);
            HWND b_dny = CreateWindowExW(0, L"BUTTON", L"Uncheck All (Deny)",WS_CHILD | WS_VISIBLE, 154, 390, 145, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_DENY_ALL), st->hInst, nullptr);
            HWND b_rel = CreateWindowExW(0, L"BUTTON", L"Reload",            WS_CHILD | WS_VISIBLE, 309, 390, 95, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_REFRESH), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->chk_ad, L"When unchecked, stops Windows from sharing a unique Advertising ID with apps for targeted ads.");
            add_tooltip(tip, hwnd, b_app,      L"Save all checked (Allow) and unchecked (Deny) privacy choices directly to the Windows Registry.");
            add_tooltip(tip, hwnd, b_dny,      L"Unchecks every permission for maximum privacy (click Apply Changes to save).");
            add_tooltip(tip, hwnd, b_rel,      L"Discard unsaved edits and re-read current Windows privacy settings.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 418, 395, 230, 20, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            reload_privacy(st);
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_BTN_APPLY: {
                    const int n = static_cast<int>(sizeof(kCapabilities) / sizeof(kCapabilities[0]));
                    int saved = 0;
                    for (int i = 0; i < n; ++i) {
                        bool allow = ListView_GetCheckState(st->lv, i) != FALSE;
                        if (write_consent_allowed(kCapabilities[i].reg_name, allow)) ++saved;
                    }
                    write_ad_id_enabled(SendMessageW(st->chk_ad, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    reload_privacy(st);
                    SetWindowTextW(st->lbl_status, (L"Saved " + std::to_wstring(saved) + L" policies.").c_str());
                    break;
                }
                case ID_BTN_DENY_ALL: {
                    int n = ListView_GetItemCount(st->lv);
                    for (int i = 0; i < n; ++i) ListView_SetCheckState(st->lv, i, FALSE);
                    SendMessageW(st->chk_ad, BM_SETCHECK, BST_UNCHECKED, 0);
                    SetWindowTextW(st->lbl_status, L"All unchecked — click Apply.");
                    break;
                }
                case ID_BTN_REFRESH:
                    reload_privacy(st);
                    SetWindowTextW(st->lbl_status, L"Reloaded from Registry.");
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

int run_applet_privacy(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = privacy_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_PrivacyApplet";
    RegisterClassExW(&wc);

    PrivacyState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Privacy & App Permissions (ConsentStore)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 676, 466, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Privacy & App Permissions",
        L"Manage Windows ConsentStore access for Camera, Microphone, Location & Advertising ID",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
