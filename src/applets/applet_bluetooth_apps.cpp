#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <bluetoothapis.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum BtAppsCtrl {
    ID_TAB_BA = 6001,
    // Tab 0: Bluetooth
    ID_LV_BT = 6010,
    ID_BTN_BT_REFRESH = 6011,
    ID_BTN_BT_REMOVE = 6012,
    ID_BTN_BT_CPL = 6013,
    // Tab 1: Installed Apps
    ID_EDIT_APP_FILTER = 6020,
    ID_LV_APPS = 6021,
    ID_BTN_APP_UNINSTALL = 6022,
    ID_BTN_APPWIZ = 6023,
    // Tab 2: Startup Programs
    ID_LV_STARTUP = 6030,
    ID_BTN_STARTUP_DEL = 6031,
    ID_BTN_STARTUP_REFRESH = 6032,
};

struct BtDeviceRow {
    BLUETOOTH_ADDRESS addr = {};
    std::wstring name;
    bool connected = false;
    bool remembered = false;
};

struct InstalledApp {
    std::wstring name;
    std::wstring publisher;
    std::wstring version;
    std::wstring uninstall_cmd;
};

struct StartupItem {
    enum Kind { RegRun, DisabledRun, StartupFile, SchedTask, UserService };
    Kind kind = RegRun;
    HKEY root = HKEY_CURRENT_USER;
    std::wstring subkey;
    std::wstring name;
    std::wstring scope;
    std::wstring command;
    bool disabled = false;
};

struct BtAppsState {
    HINSTANCE hInst = nullptr;
    int initial_tab = 0;
    HWND tab = nullptr;
    std::vector<HWND> t0, t1, t2;

    HWND lv_bt = nullptr;
    HWND edit_filter = nullptr;
    HWND lv_apps = nullptr;
    HWND lv_startup = nullptr;

    std::vector<BtDeviceRow> bt_rows;
    std::vector<InstalledApp> all_apps;
    std::vector<size_t> filtered_app_indices;
    std::vector<StartupItem> startup_rows;
};

std::wstring read_sz(HKEY hk, const wchar_t* val) {
    wchar_t buf[512] = {};
    DWORD cb = sizeof(buf);
    DWORD type = 0;
    if (RegQueryValueExW(hk, val, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ)) {
        return buf;
    }
    return {};
}

void reload_bluetooth(BtAppsState* st) {
    ListView_DeleteAllItems(st->lv_bt);
    st->bt_rows.clear();

    HMODULE bt = LoadLibraryW(L"bthprops.cpl");
    if (!bt) bt = LoadLibraryW(L"BluetoothAPIs.dll");
    if (!bt) {
        lv_add_row(st->lv_bt, {L"(Bluetooth stack not present)", L"-", L"-", L"-"});
        return;
    }

    using FindFirstFn = HBLUETOOTH_DEVICE_FIND(WINAPI*)(const BLUETOOTH_DEVICE_SEARCH_PARAMS*, BLUETOOTH_DEVICE_INFO*);
    using FindNextFn  = BOOL(WINAPI*)(HBLUETOOTH_DEVICE_FIND, BLUETOOTH_DEVICE_INFO*);
    using FindCloseFn = BOOL(WINAPI*)(HBLUETOOTH_DEVICE_FIND);

    auto pFirst = reinterpret_cast<FindFirstFn>(GetProcAddress(bt, "BluetoothFindFirstDevice"));
    auto pNext  = reinterpret_cast<FindNextFn>(GetProcAddress(bt, "BluetoothFindNextDevice"));
    auto pClose = reinterpret_cast<FindCloseFn>(GetProcAddress(bt, "BluetoothFindDeviceClose"));

    if (pFirst && pNext && pClose) {
        BLUETOOTH_DEVICE_SEARCH_PARAMS sp = {};
        sp.dwSize = sizeof(sp);
        sp.fReturnAuthenticated = TRUE;
        sp.fReturnRemembered = TRUE;
        sp.fReturnConnected = TRUE;
        sp.fReturnUnknown = FALSE;
        sp.fIssueInquiry = FALSE;

        BLUETOOTH_DEVICE_INFO di = {};
        di.dwSize = sizeof(di);
        HBLUETOOTH_DEVICE_FIND hFind = pFirst(&sp, &di);
        if (hFind) {
            do {
                BtDeviceRow row;
                row.addr = di.Address;
                row.name = di.szName[0] ? di.szName : L"(Unnamed BT Device)";
                row.connected = di.fConnected != FALSE;
                row.remembered = di.fRemembered != FALSE;
                st->bt_rows.push_back(row);

                wchar_t mac[32] = {};
                swprintf(mac, 32, L"%02X:%02X:%02X:%02X:%02X:%02X",
                         di.Address.rgBytes[5], di.Address.rgBytes[4], di.Address.rgBytes[3],
                         di.Address.rgBytes[2], di.Address.rgBytes[1], di.Address.rgBytes[0]);

                lv_add_row(st->lv_bt, {
                    row.name,
                    mac,
                    row.connected ? L"Connected" : L"Paired",
                    di.fAuthenticated ? L"Authenticated" : L"Unpaired"
                });
            } while (pNext(hFind, &di));
            pClose(hFind);
        }
    }

    if (st->bt_rows.empty()) {
        lv_add_row(st->lv_bt, {L"No paired Bluetooth devices found.", L"-", L"-", L"-"});
    }
    FreeLibrary(bt);
}

void remove_selected_bt(BtAppsState* st) {
    int sel = ListView_GetNextItem(st->lv_bt, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->bt_rows.size()) return;
    HMODULE bt = LoadLibraryW(L"bthprops.cpl");
    if (!bt) bt = LoadLibraryW(L"BluetoothAPIs.dll");
    if (!bt) return;
    using RemoveFn = DWORD(WINAPI*)(const BLUETOOTH_ADDRESS*);
    auto pRemove = reinterpret_cast<RemoveFn>(GetProcAddress(bt, "BluetoothRemoveDevice"));
    if (pRemove) {
        pRemove(&st->bt_rows[static_cast<size_t>(sel)].addr);
    }
    FreeLibrary(bt);
    reload_bluetooth(st);
}

void scan_uninstall_hive(HKEY root, const wchar_t* path, REGSAM sam, std::vector<InstalledApp>& out) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, path, 0, sam, &hk) != ERROR_SUCCESS) return;
    wchar_t sub[256];
    for (DWORD i = 0; ; ++i) {
        DWORD sz = 256;
        if (RegEnumKeyExW(hk, i, sub, &sz, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY sk = nullptr;
        if (RegOpenKeyExW(hk, sub, 0, sam, &sk) == ERROR_SUCCESS) {
            std::wstring name = read_sz(sk, L"DisplayName");
            std::wstring uninst = read_sz(sk, L"UninstallString");
            if (!name.empty() && !uninst.empty()) {
                InstalledApp app;
                app.name = name;
                app.publisher = read_sz(sk, L"Publisher");
                app.version = read_sz(sk, L"DisplayVersion");
                app.uninstall_cmd = uninst;
                out.push_back(std::move(app));
            }
            RegCloseKey(sk);
        }
    }
    RegCloseKey(hk);
}

void populate_apps(BtAppsState* st, const std::string& filter_low) {
    ListView_DeleteAllItems(st->lv_apps);
    st->filtered_app_indices.clear();
    for (size_t i = 0; i < st->all_apps.size(); ++i) {
        const auto& a = st->all_apps[i];
        if (!filter_low.empty()) {
            std::string hay = to_lower_ascii(wide_to_utf8(a.name + L" " + a.publisher));
            if (hay.find(filter_low) == std::string::npos) continue;
        }
        st->filtered_app_indices.push_back(i);
        lv_add_row(st->lv_apps, {a.name, a.version, a.publisher});
    }
}

void reload_apps(BtAppsState* st) {
    st->all_apps.clear();
    scan_uninstall_hive(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", native_reg_sam(KEY_READ), st->all_apps);
    if (is_running_under_wow64()) {
        scan_uninstall_hive(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", KEY_READ | KEY_WOW64_32KEY, st->all_apps);
    } else {
        scan_uninstall_hive(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall", KEY_READ, st->all_apps);
    }
    scan_uninstall_hive(HKEY_CURRENT_USER, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", KEY_READ, st->all_apps);
    populate_apps(st, "");
}

const wchar_t* kDisabledRunBackup = L"Software\\Win32Bridge\\DisabledStartup";

void add_startup_row(HWND lv, std::vector<StartupItem>& out, const StartupItem& si) {
    out.push_back(si);
    lv_add_row(lv, {si.name, si.scope, si.disabled ? L"Disabled" : L"Enabled", si.command});
}

void scan_startup_hive(HKEY root, const wchar_t* scope, const wchar_t* path, StartupItem::Kind kind, bool is_dis,
                       std::vector<StartupItem>& out, HWND lv) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, path, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return;
    wchar_t name[256];
    BYTE data[1024];
    for (DWORD i = 0; ; ++i) {
        DWORD nsz = 256, dsz = sizeof(data), type = 0;
        if (RegEnumValueW(hk, i, name, &nsz, nullptr, &type, data, &dsz) != ERROR_SUCCESS) break;
        if (type == REG_SZ || type == REG_EXPAND_SZ) {
            StartupItem si;
            si.kind = kind;
            si.root = root;
            si.subkey = path;
            si.name = name;
            si.scope = scope;
            si.command = reinterpret_cast<wchar_t*>(data);
            si.disabled = is_dis;
            add_startup_row(lv, out, si);
        }
    }
    RegCloseKey(hk);
}

void scan_startup_folder(const wchar_t* env_path, const wchar_t* scope, std::vector<StartupItem>& out, HWND lv) {
    wchar_t dir[MAX_PATH * 2] = {};
    if (!ExpandEnvironmentStringsW(env_path, dir, MAX_PATH * 2 - 1)) return;
    std::wstring pat = std::wstring(dir) + L"\\*";
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (_wcsicmp(fd.cFileName, L"desktop.ini") == 0) continue;
        StartupItem si;
        si.kind = StartupItem::StartupFile;
        si.name = fd.cFileName;
        si.scope = scope;
        si.command = std::wstring(dir) + L"\\" + fd.cFileName;
        size_t len = si.name.size();
        si.disabled = (len > 9 && _wcsicmp(si.name.c_str() + len - 9, L".disabled") == 0);
        add_startup_row(lv, out, si);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

void scan_third_party_services(std::vector<StartupItem>& out, HWND lv) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services", 0,
                      native_reg_sam(KEY_READ | KEY_ENUMERATE_SUB_KEYS), &hk) != ERROR_SUCCESS) return;
    wchar_t sub[256];
    int added = 0;
    for (DWORD i = 0; added < 40; ++i) {
        DWORD sz = 255;
        if (RegEnumKeyExW(hk, i, sub, &sz, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        HKEY sk = nullptr;
        if (RegOpenKeyExW(hk, sub, 0, native_reg_sam(KEY_READ), &sk) == ERROR_SUCCESS) {
            DWORD st_val = 99, svc_type = 0, cb = sizeof(DWORD), tp = 0;
            RegQueryValueExW(sk, L"Start", nullptr, &tp, reinterpret_cast<LPBYTE>(&st_val), &cb);
            cb = sizeof(DWORD);
            RegQueryValueExW(sk, L"Type", nullptr, &tp, reinterpret_cast<LPBYTE>(&svc_type), &cb);
            std::wstring img = read_sz(sk, L"ImagePath");
            RegCloseKey(sk);
            // Only show user-mode non-Microsoft services (auto or disabled)
            if ((svc_type & 0x30) != 0 && (st_val == 2 || st_val == 4) && !img.empty()) {
                std::string low = to_lower_ascii(wide_to_utf8(img));
                if (low.find("\\windows\\system32\\") == std::string::npos &&
                    low.find("%systemroot%\\system32\\") == std::string::npos &&
                    low.find("svchost.exe") == std::string::npos) {
                    StartupItem si;
                    si.kind = StartupItem::UserService;
                    si.name = sub;
                    si.scope = L"Service";
                    si.command = img;
                    si.disabled = (st_val == 4);
                    add_startup_row(lv, out, si);
                    ++added;
                }
            }
        }
    }
    RegCloseKey(hk);
}

void reload_startup(BtAppsState* st) {
    ListView_DeleteAllItems(st->lv_startup);
    st->startup_rows.clear();
    scan_startup_hive(HKEY_CURRENT_USER,  L"HKCU\\Run",      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",     StartupItem::RegRun, false, st->startup_rows, st->lv_startup);
    scan_startup_hive(HKEY_CURRENT_USER,  L"HKCU\\RunOnce",  L"Software\\Microsoft\\Windows\\CurrentVersion\\RunOnce", StartupItem::RegRun, false, st->startup_rows, st->lv_startup);
    scan_startup_hive(HKEY_LOCAL_MACHINE, L"HKLM\\Run",      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",     StartupItem::RegRun, false, st->startup_rows, st->lv_startup);
    scan_startup_hive(HKEY_CURRENT_USER,  L"HKCU\\Run (Off)",kDisabledRunBackup,                                       StartupItem::DisabledRun, true, st->startup_rows, st->lv_startup);
    scan_startup_folder(L"%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\Startup", L"Startup Dir", st->startup_rows, st->lv_startup);
    scan_third_party_services(st->startup_rows, st->lv_startup);
}

void switch_tab(BtAppsState* st, int idx) {
    auto vis = [](const std::vector<HWND>& v, bool show) {
        for (HWND h : v) ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    };
    vis(st->t0, idx == 0);
    vis(st->t1, idx == 1);
    vis(st->t2, idx == 2);
}

LRESULT CALLBACK bt_apps_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<BtAppsState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<BtAppsState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 10, 10, 720, 445,
                hwnd, reinterpret_cast<HMENU>(ID_TAB_BA), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"Bluetooth && Devices"); TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"Installed Apps && Uninstaller"); TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"Autoruns-Lite (Startup && Services)"); TabCtrl_InsertItem(st->tab, 2, &ti);

            // Tab 0: Bluetooth
            st->lv_bt = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL, 24, 48, 692, 340,
                hwnd, reinterpret_cast<HMENU>(ID_LV_BT), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_bt, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_bt, 0, L"Device Name", 240);
            lv_add_column(st->lv_bt, 1, L"MAC Address", 150);
            lv_add_column(st->lv_bt, 2, L"State", 130);
            lv_add_column(st->lv_bt, 3, L"Auth", 140);
            HWND b1 = CreateWindowExW(0, L"BUTTON", L"Refresh Devices", WS_CHILD, 24, 398, 130, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_BT_REFRESH), st->hInst, nullptr);
            HWND b2 = CreateWindowExW(0, L"BUTTON", L"Remove Selected", WS_CHILD, 164, 398, 130, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_BT_REMOVE), st->hInst, nullptr);
            HWND b3 = CreateWindowExW(0, L"BUTTON", L"Classic bthprops.cpl", WS_CHILD, 304, 398, 155, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_BT_CPL), st->hInst, nullptr);
            st->t0 = {st->lv_bt, b1, b2, b3};

            // Tab 1: Installed Apps
            HWND fl = CreateWindowExW(0, L"STATIC", L"Filter:", WS_CHILD, 24, 52, 48, 22, hwnd, nullptr, st->hInst, nullptr);
            st->edit_filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL,
                76, 48, 360, 24, hwnd, reinterpret_cast<HMENU>(ID_EDIT_APP_FILTER), st->hInst, nullptr);
            HWND u1 = CreateWindowExW(0, L"BUTTON", L"Uninstall Selected", WS_CHILD, 448, 47, 135, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_APP_UNINSTALL), st->hInst, nullptr);
            HWND u2 = CreateWindowExW(0, L"BUTTON", L"appwiz.cpl", WS_CHILD, 593, 47, 123, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_APPWIZ), st->hInst, nullptr);
            st->lv_apps = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL, 24, 82, 692, 355,
                hwnd, reinterpret_cast<HMENU>(ID_LV_APPS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_apps, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_apps, 0, L"Program Name", 340);
            lv_add_column(st->lv_apps, 1, L"Version", 110);
            lv_add_column(st->lv_apps, 2, L"Publisher", 220);
            st->t1 = {fl, st->edit_filter, u1, u2, st->lv_apps};

            // Tab 2: Autoruns-Lite (Run/RunOnce, Startup Folder, Non-MS Services)
            st->lv_startup = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | LVS_REPORT | LVS_SINGLESEL, 24, 48, 692, 340,
                hwnd, reinterpret_cast<HMENU>(ID_LV_STARTUP), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_startup, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_startup, 0, L"Entry Name", 160);
            lv_add_column(st->lv_startup, 1, L"Source", 95);
            lv_add_column(st->lv_startup, 2, L"Status", 75);
            lv_add_column(st->lv_startup, 3, L"Command / Image Path", 340);
            HWND s0 = CreateWindowExW(0, L"BUTTON", L"Disable / Re-enable (Safe)", WS_CHILD, 24, 398, 192, 28, hwnd, reinterpret_cast<HMENU>(6035), st->hInst, nullptr);
            HWND s1 = CreateWindowExW(0, L"BUTTON", L"Delete Entry", WS_CHILD, 226, 398, 120, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_STARTUP_DEL), st->hInst, nullptr);
            HWND s2 = CreateWindowExW(0, L"BUTTON", L"Task Scheduler", WS_CHILD, 356, 398, 125, 28, hwnd, reinterpret_cast<HMENU>(6036), st->hInst, nullptr);
            HWND s3 = CreateWindowExW(0, L"BUTTON", L"Refresh", WS_CHILD, 491, 398, 95, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_STARTUP_REFRESH), st->hInst, nullptr);
            st->t2 = {st->lv_startup, s0, s1, s2, s3};

            apply_font_to_children(hwnd, get_ui_font());
            reload_bluetooth(st);
            reload_apps(st);
            reload_startup(st);

            TabCtrl_SetCurSel(st->tab, st->initial_tab);
            switch_tab(st, st->initial_tab);
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_TAB_BA && nm->code == TCN_SELCHANGE) {
                switch_tab(st, TabCtrl_GetCurSel(st->tab));
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_EDIT_APP_FILTER && HIWORD(wp) == EN_CHANGE) {
                wchar_t buf[256] = {};
                GetWindowTextW(st->edit_filter, buf, 255);
                populate_apps(st, to_lower_ascii(wide_to_utf8(buf)));
                return 0;
            }
            switch (id) {
                case ID_BTN_BT_REFRESH: reload_bluetooth(st); break;
                case ID_BTN_BT_REMOVE:  remove_selected_bt(st); break;
                case ID_BTN_BT_CPL:     launch_shell_command(L"control.exe bthprops.cpl"); break;
                case ID_BTN_APPWIZ:     launch_shell_command(L"control.exe appwiz.cpl"); break;
                case ID_BTN_APP_UNINSTALL: {
                    int sel = ListView_GetNextItem(st->lv_apps, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->filtered_app_indices.size()) {
                        const auto& app = st->all_apps[st->filtered_app_indices[static_cast<size_t>(sel)]];
                        launch_shell_command(app.uninstall_cmd);
                    }
                    break;
                }
                case ID_BTN_STARTUP_REFRESH: reload_startup(st); break;
                case 6036: launch_shell_command(L"taskschd.msc"); break;
                case 6035: { // Safe Reversible Disable / Re-enable
                    int sel = ListView_GetNextItem(st->lv_startup, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->startup_rows.size()) break;
                    const auto& si = st->startup_rows[static_cast<size_t>(sel)];
                    if (si.kind == StartupItem::RegRun && si.root == HKEY_CURRENT_USER) {
                        HKEY bk = nullptr;
                        if (RegCreateKeyExW(HKEY_CURRENT_USER, kDisabledRunBackup, 0, nullptr, 0, KEY_WRITE, nullptr, &bk, nullptr) == ERROR_SUCCESS) {
                            RegSetValueExW(bk, si.name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(si.command.c_str()),
                                           static_cast<DWORD>((si.command.size() + 1) * sizeof(wchar_t)));
                            RegCloseKey(bk);
                        }
                        HKEY hk = nullptr;
                        if (RegOpenKeyExW(si.root, si.subkey.c_str(), 0, KEY_SET_VALUE, &hk) == ERROR_SUCCESS) {
                            RegDeleteValueW(hk, si.name.c_str());
                            RegCloseKey(hk);
                        }
                        reload_startup(st);
                    } else if (si.kind == StartupItem::DisabledRun) {
                        HKEY rk = nullptr;
                        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0, KEY_WRITE, nullptr, &rk, nullptr) == ERROR_SUCCESS) {
                            RegSetValueExW(rk, si.name.c_str(), 0, REG_SZ, reinterpret_cast<const BYTE*>(si.command.c_str()),
                                           static_cast<DWORD>((si.command.size() + 1) * sizeof(wchar_t)));
                            RegCloseKey(rk);
                        }
                        HKEY bk = nullptr;
                        if (RegOpenKeyExW(HKEY_CURRENT_USER, kDisabledRunBackup, 0, KEY_SET_VALUE, &bk) == ERROR_SUCCESS) {
                            RegDeleteValueW(bk, si.name.c_str());
                            RegCloseKey(bk);
                        }
                        reload_startup(st);
                    } else if (si.kind == StartupItem::StartupFile) {
                        std::wstring dst = si.disabled
                            ? si.command.substr(0, si.command.size() - 9)
                            : (si.command + L".disabled");
                        MoveFileW(si.command.c_str(), dst.c_str());
                        reload_startup(st);
                    } else if (si.kind == StartupItem::UserService) {
                        SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
                        if (scm) {
                            SC_HANDLE svc = OpenServiceW(scm, si.name.c_str(), SERVICE_CHANGE_CONFIG);
                            if (svc) {
                                ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, si.disabled ? SERVICE_AUTO_START : SERVICE_DISABLED,
                                                     SERVICE_NO_CHANGE, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
                                CloseServiceHandle(svc);
                            }
                            CloseServiceHandle(scm);
                        }
                        reload_startup(st);
                    } else {
                        MessageBoxW(hwnd, L"Disabling HKLM\\Run entries safely requires Administrator privileges.",
                                    L"Autoruns-Lite", MB_OK | MB_ICONINFORMATION);
                    }
                    break;
                }
                case ID_BTN_STARTUP_DEL: {
                    int sel = ListView_GetNextItem(st->lv_startup, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->startup_rows.size()) {
                        const auto& si = st->startup_rows[static_cast<size_t>(sel)];
                        if (si.kind == StartupItem::RegRun || si.kind == StartupItem::DisabledRun) {
                            HKEY hk = nullptr;
                            if (RegOpenKeyExW(si.root, si.subkey.c_str(), 0, KEY_SET_VALUE, &hk) == ERROR_SUCCESS) {
                                RegDeleteValueW(hk, si.name.c_str());
                                RegCloseKey(hk);
                                reload_startup(st);
                            } else {
                                MessageBoxW(hwnd, L"Deleting HKLM startup entries requires Administrator privileges.",
                                            L"Autoruns-Lite", MB_OK | MB_ICONWARNING);
                            }
                        } else if (si.kind == StartupItem::StartupFile) {
                            DeleteFileW(si.command.c_str());
                            reload_startup(st);
                        }
                    }
                    break;
                }
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_applet_bluetooth_apps(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = bt_apps_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_BtAppsApplet";
    RegisterClassExW(&wc);

    BtAppsState st;
    st.hInst = hInst;
    st.initial_tab = initial_tab;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Bluetooth, Installed Apps & Autoruns-Lite",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 756, 502, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Bluetooth, Apps & Autoruns-Lite",
        L"Manage paired devices, uninstall Win32 apps & safely disable startup/service entries",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
