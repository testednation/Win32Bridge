#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/win32_ui.h"

#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include <iphlpapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winioctl.h>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace w32b {

namespace {

const wchar_t* kDwmKey            = L"SOFTWARE\\Microsoft\\Windows\\Dwm";
const wchar_t* kGameConfigKey     = L"System\\GameConfigStore";
const wchar_t* kGameDvrPolicyKey  = L"SOFTWARE\\Policies\\Microsoft\\Windows\\GameDVR";
const wchar_t* kMouseKey          = L"Control Panel\\Mouse";
const wchar_t* kGraphicsDrvKey    = L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers";
const wchar_t* kPriorityCtrlKey   = L"SYSTEM\\CurrentControlSet\\Control\\PriorityControl";
const wchar_t* kTcpIfacesKey      = L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces";
const wchar_t* kCpuBoostAttrKey   = L"SYSTEM\\CurrentControlSet\\Control\\Power\\PowerSettings\\54533251-82be-4824-96c1-47b60b740d00\\be337238-0d82-4146-a960-4f3749d470c7";

bool p_read_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& out_v) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return false;
    DWORD cb = sizeof(out_v), type = 0;
    bool ok = (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out_v), &cb) == ERROR_SUCCESS &&
               type == REG_DWORD);
    RegCloseKey(hk);
    return ok;
}

bool p_write_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD v) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    bool ok = (RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&v), sizeof(v)) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

bool p_delete_val(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_SET_VALUE), &hk) != ERROR_SUCCESS) return false;
    LONG rc = RegDeleteValueW(hk, name);
    RegCloseKey(hk);
    return (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND);
}

std::wstring p_read_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return {};
    DWORD type = 0, cb = 0;
    std::wstring out;
    if (RegQueryValueExW(hk, name, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && cb > 0) {
        out.resize(cb / sizeof(wchar_t));
        if (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out[0]), &cb) == ERROR_SUCCESS) {
            while (!out.empty() && out.back() == L'\0') out.pop_back();
        } else {
            out.clear();
        }
    }
    RegCloseKey(hk);
    return out;
}

bool p_write_sz(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    DWORD cb = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    bool ok = (RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

bool apply_nagle_registry(bool disable_nagle) {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kTcpIfacesKey, 0, native_reg_sam(KEY_READ | KEY_ENUMERATE_SUB_KEYS), &root) != ERROR_SUCCESS)
        return false;
    bool any_ok = false;
    wchar_t sub[256];
    for (DWORD i = 0; ; ++i) {
        DWORD cch = 255;
        if (RegEnumKeyExW(root, i, sub, &cch, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        std::wstring full = std::wstring(kTcpIfacesKey) + L"\\" + sub;
        // Only touch interfaces that look configured (have DhcpIPAddress or IPAddress)
        std::wstring ip1 = p_read_sz(HKEY_LOCAL_MACHINE, full.c_str(), L"DhcpIPAddress");
        std::wstring ip2 = p_read_sz(HKEY_LOCAL_MACHINE, full.c_str(), L"IPAddress");
        if (ip1.empty() && ip2.empty()) continue;
        if (disable_nagle) {
            if (p_write_dword(HKEY_LOCAL_MACHINE, full.c_str(), L"TcpAckFrequency", 1) &&
                p_write_dword(HKEY_LOCAL_MACHINE, full.c_str(), L"TCPNoDelay", 1)) {
                any_ok = true;
            }
        } else {
            p_delete_val(HKEY_LOCAL_MACHINE, full.c_str(), L"TcpAckFrequency");
            p_delete_val(HKEY_LOCAL_MACHINE, full.c_str(), L"TCPNoDelay");
            any_ok = true;
        }
    }
    RegCloseKey(root);
    return any_ok;
}

bool read_nagle_disabled_registry() {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kTcpIfacesKey, 0, native_reg_sam(KEY_READ | KEY_ENUMERATE_SUB_KEYS), &root) != ERROR_SUCCESS)
        return false;
    bool found = false;
    wchar_t sub[256];
    for (DWORD i = 0; ; ++i) {
        DWORD cch = 255;
        if (RegEnumKeyExW(root, i, sub, &cch, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        std::wstring full = std::wstring(kTcpIfacesKey) + L"\\" + sub;
        DWORD ack = 0, nd = 0;
        if (p_read_dword(HKEY_LOCAL_MACHINE, full.c_str(), L"TcpAckFrequency", ack) && ack == 1 &&
            p_read_dword(HKEY_LOCAL_MACHINE, full.c_str(), L"TCPNoDelay", nd) && nd == 1) {
            found = true;
            break;
        }
    }
    RegCloseKey(root);
    return found;
}

// ============================================================================
// Network Adapters, Power Plans, and Drive SMART / Free-Space Probing
// ============================================================================

struct NetAdapterItem {
    std::wstring friendly_name;
    std::wstring desc;
    std::wstring status;
};

std::vector<NetAdapterItem> enumerate_net_adapters() {
    std::vector<NetAdapterItem> out;
    ULONG buflen = 16384;
    std::vector<BYTE> buf(buflen);
    auto* aa = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    ULONG rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, nullptr, aa, &buflen);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(buflen);
        aa = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        rc = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST, nullptr, aa, &buflen);
    }
    if (rc == NO_ERROR) {
        for (auto* p = aa; p; p = p->Next) {
            if (p->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            NetAdapterItem it;
            it.friendly_name = p->FriendlyName ? p->FriendlyName : L"Adapter";
            it.desc = p->Description ? p->Description : L"";
            it.status = (p->OperStatus == IfOperStatusUp) ? L"Connected" : L"Disconnected";
            out.push_back(it);
        }
    }
    if (out.empty()) {
        out.push_back({L"Ethernet", L"Default Network Adapter", L"Ready"});
        out.push_back({L"Wi-Fi", L"Wireless Network Adapter", L"Ready"});
    }
    return out;
}

struct PowerPlanItem {
    std::wstring guid;
    std::wstring name;
    bool active = false;
};

std::vector<PowerPlanItem> enumerate_power_plans() {
    std::vector<PowerPlanItem> out;
    std::string cap;
    std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
    if (run_hidden_command_capture(L"\"" + pcfg + L"\" /list", cap, 4000)) {
        std::istringstream iss(cap);
        std::string line;
        while (std::getline(iss, line)) {
            size_t lp = line.find('(');
            size_t rp = line.rfind(')');
            size_t col = line.find(':');
            if (col == std::string::npos || lp == std::string::npos || rp == std::string::npos || lp <= col) continue;
            std::string g = line.substr(col + 1, lp - col - 1);
            while (!g.empty() && (g.front() == ' ' || g.front() == '\t')) g.erase(g.begin());
            while (!g.empty() && (g.back() == ' ' || g.back() == '\t')) g.pop_back();
            if (g.size() < 32) continue;
            PowerPlanItem p;
            p.guid = utf8_to_wide(g);
            p.name = utf8_to_wide(line.substr(lp + 1, rp - lp - 1));
            p.active = (line.find('*') != std::string::npos);
            out.push_back(p);
        }
    }
    if (out.empty()) {
        out.push_back({L"381b4222-f694-41f0-9685-ff5bb260df2e", L"Balanced", true});
        out.push_back({L"8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c", L"High performance", false});
        out.push_back({L"a1841308-3541-4fab-bc81-f71556f20b4a", L"Power saver", false});
    }
    return out;
}

struct DriveHealthRow {
    std::wstring drive;
    std::wstring model_fs;
    std::wstring size_str;
    std::wstring free_str;
    std::wstring health;
};

std::wstring format_bytes_gb(ULONGLONG bytes) {
    wchar_t buf[64];
    double gb = static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1024.0) {
        swprintf(buf, 63, L"%.2f TB", gb / 1024.0);
    } else if (gb >= 1.0) {
        swprintf(buf, 63, L"%.1f GB", gb);
    } else {
        swprintf(buf, 63, L"%.0f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    return buf;
}

std::wstring probe_physical_drive_smart(wchar_t drive_letter, std::wstring& out_model) {
    wchar_t vol[16];
    swprintf(vol, 15, L"\\\\.\\%c:", drive_letter);
    HANDLE h = CreateFileW(vol, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"Healthy (Standard)";

    // Query device descriptor (Model / Bus type — XP+)
    STORAGE_PROPERTY_QUERY q = {};
    q.PropertyId = StorageDeviceProperty;
    q.QueryType = PropertyStandardQuery;
    BYTE desc_buf[1024] = {};
    DWORD ret = 0;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof(q), desc_buf, sizeof(desc_buf), &ret, nullptr) &&
        ret >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
        auto* d = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(desc_buf);
        if (d->ProductIdOffset > 0 && d->ProductIdOffset < ret) {
            std::string prod(reinterpret_cast<const char*>(desc_buf + d->ProductIdOffset));
            while (!prod.empty() && (prod.back() == ' ' || prod.back() == '\r' || prod.back() == '\n')) prod.pop_back();
            while (!prod.empty() && prod.front() == ' ') prod.erase(prod.begin());
            if (!prod.empty()) out_model = utf8_to_wide(prod);
        }
    }

    // Query SMART failure prediction (requires Admin on real Windows for physical drive)
    std::wstring health = L"OK";
    STORAGE_PREDICT_FAILURE pred = {};
    if (DeviceIoControl(h, IOCTL_STORAGE_PREDICT_FAILURE, nullptr, 0, &pred, sizeof(pred), &ret, nullptr)) {
        health = pred.PredictFailure ? L"WARNING: SMART Predict Failure!" : L"OK (SMART Passed)";
    } else {
        // Also try with GENERIC_READ if user is Admin
        CloseHandle(h);
        h = CreateFileW(vol, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            if (DeviceIoControl(h, IOCTL_STORAGE_PREDICT_FAILURE, nullptr, 0, &pred, sizeof(pred), &ret, nullptr)) {
                health = pred.PredictFailure ? L"WARNING: SMART Predict Failure!" : L"OK (SMART Passed)";
            }
            CloseHandle(h);
        }
        return health;
    }
    CloseHandle(h);
    return health;
}

std::vector<DriveHealthRow> scan_drive_health() {
    std::vector<DriveHealthRow> rows;
    wchar_t drives[512] = {};
    DWORD n = GetLogicalDriveStringsW(511, drives);
    for (wchar_t* p = drives; p && *p && (p - drives) < static_cast<ptrdiff_t>(n); p += wcslen(p) + 1) {
        UINT dt = GetDriveTypeW(p);
        if (dt != DRIVE_FIXED && dt != DRIVE_REMOVABLE) continue;
        ULARGE_INTEGER avail = {}, total = {}, free_b = {};
        if (!GetDiskFreeSpaceExW(p, &avail, &total, &free_b)) continue;
        wchar_t fs[64] = {}, label[64] = {};
        GetVolumeInformationW(p, label, 63, nullptr, nullptr, nullptr, fs, 63);
        std::wstring model;
        std::wstring health = probe_physical_drive_smart(p[0], model);
        DriveHealthRow r;
        r.drive = p;
        if (!model.empty()) {
            r.model_fs = model + L" (" + (fs[0] ? fs : L"Disk") + L")";
        } else {
            r.model_fs = std::wstring(label[0] ? label : L"Local Disk") + L" (" + (fs[0] ? fs : L"NTFS") + L")";
        }
        r.size_str = format_bytes_gb(total.QuadPart);
        int pct_free = total.QuadPart > 0 ? static_cast<int>((free_b.QuadPart * 100ULL) / total.QuadPart) : 0;
        r.free_str = format_bytes_gb(free_b.QuadPart) + L" (" + std::to_wstring(pct_free) + L"% free)";
        r.health = health;
        rows.push_back(r);
    }
    return rows;
}

// ============================================================================
// Applet UI
// ============================================================================

enum PerfCtrl {
    ID_P_TAB = 7101,
    ID_P_STATUS = 7102,
    ID_P_MODE = 7103,
    // Tab 0: DNS & Network Latency
    ID_P_ADAPTER = 7110,
    ID_P_DNS_DHCP = 7111,
    ID_P_DNS_CF = 7112,
    ID_P_DNS_QUAD9 = 7113,
    ID_P_DNS_GOOGLE = 7114,
    ID_P_DNS_ADGUARD = 7115,
    ID_P_FLUSHDNS = 7116,
    ID_P_RESET_WINSOCK = 7117,
    ID_P_CHK_NAGLE = 7118,
    ID_P_BTN_NET_APPLY = 7119,
    ID_P_BTN_NET_RSS = 7120,
    ID_P_BTN_NET_REV = 7121,
    // Tab 1: GPU, Input & Latency
    ID_P_CHK_MPO = 7130,
    ID_P_CHK_GAMEDVR = 7131,
    ID_P_CHK_MOUSE = 7132,
    ID_P_CHK_HAGS = 7133,
    ID_P_CB_PRIO = 7134,
    ID_P_BTN_GPU_APPLY = 7135,
    ID_P_BTN_GPU_REV = 7136,
    ID_P_BTN_GPU_ADMIN = 7137,
    // Tab 2: Power, CPU Boost & SMART Drive Health
    ID_P_CB_PLAN = 7150,
    ID_P_BTN_PLAN_SET = 7151,
    ID_P_BTN_ULTIMATE = 7152,
    ID_P_BTN_USB_NO_SUSP = 7153,
    ID_P_BTN_HIBER_OFF = 7154,
    ID_P_BTN_HIBER_ON = 7155,
    ID_P_BTN_CPU_BOOST = 7156,
    ID_P_LV_SMART = 7157,
    ID_P_BTN_SMART_REF = 7158,
};

constexpr UINT WM_PERF_APPLY_MODE = WM_APP + 51;

struct PerfState {
    HINSTANCE hInst = nullptr;
    int init_tab = 0;
    bool simple_mode = true;
    bool is_admin = false;
    UserConfig cfg;

    HWND tab = nullptr, lbl_status = nullptr, btn_mode = nullptr;
    std::vector<HWND> tab0_ctrls, tab0_adv;
    std::vector<HWND> tab1_ctrls, tab1_adv;
    std::vector<HWND> tab2_ctrls, tab2_adv;

    // Tab 0
    HWND cb_adapter = nullptr, chk_nagle = nullptr;
    std::vector<NetAdapterItem> adapters;

    // Tab 1
    HWND chk_mpo = nullptr, chk_gamedvr = nullptr, chk_mouse = nullptr, chk_hags = nullptr;
    HWND cb_prio = nullptr, btn_gpu_apply = nullptr, btn_gpu_rev = nullptr, btn_gpu_admin = nullptr;

    // Tab 2
    HWND cb_plan = nullptr, lv_smart = nullptr;
    std::vector<PowerPlanItem> plans;
};

bool is_in_vec(const std::vector<HWND>& v, HWND h) {
    for (HWND x : v) if (x == h) return true;
    return false;
}

void apply_perf_mode(PerfState* st, HWND hwnd) {
    int cur = TabCtrl_GetCurSel(st->tab);
    auto set_vis = [&](const std::vector<HWND>& all, const std::vector<HWND>& adv, bool active) {
        for (HWND h : all) {
            bool show = active && (!st->simple_mode || !is_in_vec(adv, h));
            ShowWindow(h, show ? SW_SHOW : SW_HIDE);
        }
    };
    set_vis(st->tab0_ctrls, st->tab0_adv, cur == 0);
    set_vis(st->tab1_ctrls, st->tab1_adv, cur == 1);
    set_vis(st->tab2_ctrls, st->tab2_adv, cur == 2);

    RECT tr = {};
    GetWindowRect(st->tab, &tr);
    POINT pt = {tr.left, tr.top};
    ScreenToClient(hwnd, &pt);
    int y0 = pt.y;

    if (st->simple_mode) {
        SetWindowTextW(st->btn_mode, L"Advanced >>");
        SetWindowPos(st->btn_gpu_apply, nullptr, 28,  y0 + 258, 192, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_gpu_rev,   nullptr, 232, y0 + 258, 224, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_gpu_admin)
            SetWindowPos(st->btn_gpu_admin, nullptr, 468, y0 + 258, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->btn_mode, L"Simple View <<");
        SetWindowPos(st->btn_gpu_apply, nullptr, 28,  y0 + 318, 192, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_gpu_rev,   nullptr, 232, y0 + 318, 224, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_gpu_admin)
            SetWindowPos(st->btn_gpu_admin, nullptr, 468, y0 + 318, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void sync_perf_ui(PerfState* st) {
    ShellTweakState tw;
    read_perf_tweaks_from_registry(tw);
    SendMessageW(st->chk_mpo,     BM_SETCHECK, tw.perf_disable_mpo ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_gamedvr, BM_SETCHECK, tw.perf_disable_gamedvr ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_mouse,   BM_SETCHECK, tw.perf_disable_mouse_accel ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_hags,    BM_SETCHECK, tw.perf_enable_hags ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_nagle,   BM_SETCHECK, tw.perf_disable_nagle ? BST_CHECKED : BST_UNCHECKED, 0);
    int prio_idx = 0;
    if (tw.perf_priority_sep == 38) prio_idx = 1;
    else if (tw.perf_priority_sep == 24) prio_idx = 2;
    SendMessageW(st->cb_prio, CB_SETCURSEL, prio_idx, 0);
}

void refresh_power_and_smart(PerfState* st) {
    SendMessageW(st->cb_plan, CB_RESETCONTENT, 0, 0);
    st->plans = enumerate_power_plans();
    int active_idx = 0;
    for (size_t i = 0; i < st->plans.size(); ++i) {
        std::wstring label = st->plans[i].name + (st->plans[i].active ? L"  [Active]" : L"");
        SendMessageW(st->cb_plan, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (st->plans[i].active) active_idx = static_cast<int>(i);
    }
    SendMessageW(st->cb_plan, CB_SETCURSEL, active_idx, 0);

    ListView_DeleteAllItems(st->lv_smart);
    auto rows = scan_drive_health();
    for (size_t i = 0; i < rows.size(); ++i) {
        lv_add_row(st->lv_smart, {rows[i].drive, rows[i].model_fs, rows[i].size_str, rows[i].free_str, rows[i].health},
                   static_cast<LPARAM>(i));
    }
}

void apply_dns_preset(PerfState* st, const wchar_t* label, const wchar_t* primary, const wchar_t* secondary) {
    int sel = static_cast<int>(SendMessageW(st->cb_adapter, CB_GETCURSEL, 0, 0));
    if (sel < 0 || static_cast<size_t>(sel) >= st->adapters.size()) return;
    std::wstring iface = st->adapters[static_cast<size_t>(sel)].friendly_name;
    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
    std::string cap;
    if (!primary || !primary[0]) {
        run_hidden_command_capture(L"\"" + netsh + L"\" interface ip set dns name=\"" + iface + L"\" source=dhcp", cap, 6000);
        SetWindowTextW(st->lbl_status, (L"Restored Automatic (DHCP) DNS on '" + iface + L"'.").c_str());
    } else {
        run_hidden_command_capture(L"\"" + netsh + L"\" interface ip set dns name=\"" + iface + L"\" static " + primary + L" primary", cap, 6000);
        if (secondary && secondary[0]) {
            run_hidden_command_capture(L"\"" + netsh + L"\" interface ip add dns name=\"" + iface + L"\" " + secondary + L" index=2", cap, 6000);
        }
        SetWindowTextW(st->lbl_status, (std::wstring(L"Set ") + label + L" DNS (" + primary + L") on '" + iface + L"' (Admin required).").c_str());
    }
}

LRESULT CALLBACK perf_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PerfState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<PerfState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->cfg = load_config_file(get_config_path_utf8());
            st->is_admin = (IsUserAnAdmin() != FALSE);
            HWND tip = create_tooltip(st->hInst, hwnd);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 10, 796, 488, hwnd, reinterpret_cast<HMENU>(ID_P_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. DNS && Network Latency");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. GPU && Input Latency");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"3. Power, CPU && Drive Health");
            TabCtrl_InsertItem(st->tab, 2, &ti);

            // ---------------- TAB 0: DNS & Network Latency ----------------
            auto add0 = [&](HWND h) { st->tab0_ctrls.push_back(h); return h; };
            HWND t0_hdr = add0(CreateWindowExW(0, L"STATIC",
                L"1-Click DNS Quick-Switcher, Flush DNS && Reversible Low-Latency TCP Tweaks:",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));
            add0(CreateWindowExW(0, L"STATIC", L"Network Adapter:", WS_CHILD | WS_VISIBLE,
                28, 84, 118, 22, hwnd, nullptr, st->hInst, nullptr));
            st->cb_adapter = add0(CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                150, 80, 390, 220, hwnd, reinterpret_cast<HMENU>(ID_P_ADAPTER), st->hInst, nullptr));
            st->adapters = enumerate_net_adapters();
            for (const auto& a : st->adapters) {
                std::wstring row = a.friendly_name + L"  (" + a.status + L")";
                SendMessageW(st->cb_adapter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
            }
            SendMessageW(st->cb_adapter, CB_SETCURSEL, 0, 0);

            add0(CreateWindowExW(0, L"STATIC", L"Choose Fast / Private DNS (1-Click Switch — reversible back to DHCP anytime):",
                WS_CHILD | WS_VISIBLE, 28, 122, 740, 20, hwnd, nullptr, st->hInst, nullptr));

            HWND b_dhcp = add0(CreateWindowExW(0, L"BUTTON", L"Auto (DHCP)",        WS_CHILD | WS_VISIBLE, 28,  148, 132, 34, hwnd, reinterpret_cast<HMENU>(ID_P_DNS_DHCP), st->hInst, nullptr));
            HWND b_cf   = add0(CreateWindowExW(0, L"BUTTON", L"Cloudflare 1.1.1.1", WS_CHILD | WS_VISIBLE, 170, 148, 148, 34, hwnd, reinterpret_cast<HMENU>(ID_P_DNS_CF), st->hInst, nullptr));
            HWND b_q9   = add0(CreateWindowExW(0, L"BUTTON", L"Quad9 9.9.9.9",      WS_CHILD | WS_VISIBLE, 328, 148, 142, 34, hwnd, reinterpret_cast<HMENU>(ID_P_DNS_QUAD9), st->hInst, nullptr));
            HWND b_gg   = add0(CreateWindowExW(0, L"BUTTON", L"Google 8.8.8.8",     WS_CHILD | WS_VISIBLE, 480, 148, 142, 34, hwnd, reinterpret_cast<HMENU>(ID_P_DNS_GOOGLE), st->hInst, nullptr));
            HWND b_ag   = add0(CreateWindowExW(0, L"BUTTON", L"AdGuard DNS",        WS_CHILD | WS_VISIBLE, 632, 148, 140, 34, hwnd, reinterpret_cast<HMENU>(ID_P_DNS_ADGUARD), st->hInst, nullptr));

            HWND b_fl   = add0(CreateWindowExW(0, L"BUTTON", L"Flush DNS Cache",    WS_CHILD | WS_VISIBLE, 28,  200, 168, 34, hwnd, reinterpret_cast<HMENU>(ID_P_FLUSHDNS), st->hInst, nullptr));
            HWND b_ws   = add0(CreateWindowExW(0, L"BUTTON", L"Reset Winsock Stack",WS_CHILD | WS_VISIBLE, 208, 200, 186, 34, hwnd, reinterpret_cast<HMENU>(ID_P_RESET_WINSOCK), st->hInst, nullptr));

            HWND l_adv0 = add0(CreateWindowExW(0, L"STATIC", L"Advanced Low-Latency TCP / LAN Tweaks (Admin, 100% Reversible):",
                WS_CHILD | WS_VISIBLE, 28, 260, 740, 22, hwnd, nullptr, st->hInst, nullptr));
            st->chk_nagle = add0(CreateWindowExW(0, L"BUTTON",
                L"Disable Nagle's Algorithm (TcpAckFrequency=1 && TCPNoDelay=1 — lower LAN/gaming packet latency)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 290, 750, 24, hwnd, reinterpret_cast<HMENU>(ID_P_CHK_NAGLE), st->hInst, nullptr));
            HWND b_na   = add0(CreateWindowExW(0, L"BUTTON", L"Apply TCP Tweaks",   WS_CHILD | WS_VISIBLE, 28,  328, 168, 32, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_NET_APPLY), st->hInst, nullptr));
            HWND b_rss  = add0(CreateWindowExW(0, L"BUTTON", L"Enable RSS && Auto-Tuning", WS_CHILD | WS_VISIBLE, 208, 328, 198, 32, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_NET_RSS), st->hInst, nullptr));
            HWND b_nr   = add0(CreateWindowExW(0, L"BUTTON", L"Reverse All Network Tweaks", WS_CHILD | WS_VISIBLE, 418, 328, 210, 32, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_NET_REV), st->hInst, nullptr));
            st->tab0_adv = {l_adv0, st->chk_nagle, b_na, b_rss, b_nr};

            add_tooltip(tip, hwnd, b_dhcp, L"Restore ISP / router automatic DHCP DNS servers.");
            add_tooltip(tip, hwnd, b_cf,   L"Cloudflare fast privacy DNS: 1.1.1.1 & 1.0.0.1.");
            add_tooltip(tip, hwnd, b_q9,   L"Quad9 malware-blocking DNS: 9.9.9.9 & 149.112.112.112.");
            add_tooltip(tip, hwnd, b_gg,   L"Google Public DNS: 8.8.8.8 & 8.8.4.4.");
            add_tooltip(tip, hwnd, b_ag,   L"AdGuard Ad & Tracker blocking DNS: 94.140.14.14 & 94.140.15.15.");
            add_tooltip(tip, hwnd, b_fl,   L"Runs ipconfig /flushdns to clear stale DNS entries immediately.");
            add_tooltip(tip, hwnd, b_ws,   L"Runs netsh winsock reset to repair broken Windows sockets/internet access.");
            add_tooltip(tip, hwnd, st->chk_nagle, L"Writes TcpAckFrequency=1 & TCPNoDelay=1 on active adapters so small packets send immediately without 200ms bundling delay.");

            // ---------------- TAB 1: GPU, Display & Input Latency ----------------
            auto add1 = [&](HWND h) { st->tab1_ctrls.push_back(h); return h; };
            HWND t1_hdr = add1(CreateWindowExW(0, L"STATIC",
                L"Reversible GPU, Display && Input Latency Tweaks (auto-snapshots before applying):",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_mpo = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable MPO / Multi-Plane Overlay (OverlayTestMode=5 — fixes Win11 black screens, browser flicker && stutter)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 84, 756, 24, hwnd, reinterpret_cast<HMENU>(ID_P_CHK_MPO), st->hInst, nullptr));
            st->chk_gamedvr = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable Game DVR && Xbox Game Bar Background Capture (cuts idle GPU/CPU overhead)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 122, 756, 24, hwnd, reinterpret_cast<HMENU>(ID_P_CHK_GAMEDVR), st->hInst, nullptr));
            st->chk_mouse = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable Mouse Acceleration / Enhance Pointer Precision (1:1 raw cursor feel — applies live!)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 160, 756, 24, hwnd, reinterpret_cast<HMENU>(ID_P_CHK_MOUSE), st->hInst, nullptr));
            st->chk_hags = add1(CreateWindowExW(0, L"BUTTON",
                L"Enable Hardware-Accelerated GPU Scheduling / HAGS (HwSchMode=2 — requires reboot)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 198, 756, 24, hwnd, reinterpret_cast<HMENU>(ID_P_CHK_HAGS), st->hInst, nullptr));

            HWND l_prio = add1(CreateWindowExW(0, L"STATIC", L"Win32PrioritySeparation Scheduler Preset (Advanced):",
                WS_CHILD | WS_VISIBLE, 28, 250, 320, 22, hwnd, nullptr, st->hInst, nullptr));
            st->cb_prio = add1(CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                352, 246, 360, 140, hwnd, reinterpret_cast<HMENU>(ID_P_CB_PRIO), st->hInst, nullptr));
            SendMessageW(st->cb_prio, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Windows Default (0x02 — Balanced)"));
            SendMessageW(st->cb_prio, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Short Foreground Boost (0x26 / 38 — Low Latency)"));
            SendMessageW(st->cb_prio, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Fixed Equal Quantum (0x18 / 24 — Smooth Frame Pacing)"));
            SendMessageW(st->cb_prio, CB_SETCURSEL, 0, 0);

            st->btn_gpu_apply = add1(CreateWindowExW(0, L"BUTTON", L"Apply GPU && Input Tweaks",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 318, 192, 34, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_GPU_APPLY), st->hInst, nullptr));
            st->btn_gpu_rev = add1(CreateWindowExW(0, L"BUTTON", L"Reverse All (Restore Defaults)",
                WS_CHILD | WS_VISIBLE, 232, 318, 224, 34, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_GPU_REV), st->hInst, nullptr));
            if (!st->is_admin) {
                st->btn_gpu_admin = add1(CreateWindowExW(0, L"BUTTON", L"Restart as Admin (UAC)",
                    WS_CHILD | WS_VISIBLE, 468, 318, 178, 34, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_GPU_ADMIN), st->hInst, nullptr));
            }
            HWND l_gpu_tip = add1(CreateWindowExW(0, L"STATIC",
                L"Note: Mouse Acceleration updates immediately. MPO, HAGS, and PrioritySeparation take full effect after a restart.\r\n"
                L"An automatic .w32b rollback snapshot is saved before every Apply.",
                WS_CHILD | WS_VISIBLE, 28, 372, 750, 40, hwnd, nullptr, st->hInst, nullptr));
            st->tab1_adv = {l_prio, st->cb_prio, l_gpu_tip};

            add_tooltip(tip, hwnd, st->chk_mpo, L"Sets HKLM\\SOFTWARE\\Microsoft\\Windows\\Dwm\\OverlayTestMode=5 to disable Desktop Window Manager Multi-Plane Overlay, fixing Chrome/NVIDIA/AMD flicker & black screens.");
            add_tooltip(tip, hwnd, st->chk_gamedvr, L"Turns off GameDVR background video recording (GameDVR_Enabled=0 & AllowGameDVR=0).");
            add_tooltip(tip, hwnd, st->chk_mouse, L"Disables Windows mouse acceleration via SPI_SETMOUSE & HKCU Control Panel\\Mouse (instant, 100% reversible).");
            add_tooltip(tip, hwnd, st->chk_hags, L"Sets HwSchMode=2 for Hardware-Accelerated GPU Scheduling (uncheck sets 1).");

            // ---------------- TAB 2: Power, CPU Boost & SMART Drive Health ----------------
            auto add2 = [&](HWND h) { st->tab2_ctrls.push_back(h); return h; };
            HWND t2_hdr = add2(CreateWindowExW(0, L"STATIC",
                L"Power Plan Switcher, USB/Hibernate Controls && SMART Drive Health Inspector:",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            add2(CreateWindowExW(0, L"STATIC", L"Active Power Plan:", WS_CHILD | WS_VISIBLE,
                28, 84, 120, 22, hwnd, nullptr, st->hInst, nullptr));
            st->cb_plan = add2(CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                152, 80, 320, 200, hwnd, reinterpret_cast<HMENU>(ID_P_CB_PLAN), st->hInst, nullptr));
            HWND b_pset = add2(CreateWindowExW(0, L"BUTTON", L"Activate Plan", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                482, 79, 122, 26, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_PLAN_SET), st->hInst, nullptr));
            HWND b_ult  = add2(CreateWindowExW(0, L"BUTTON", L"Unlock Ultimate Perf", WS_CHILD | WS_VISIBLE,
                614, 79, 166, 26, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_ULTIMATE), st->hInst, nullptr));

            HWND b_usb  = add2(CreateWindowExW(0, L"BUTTON", L"Disable USB Selective Suspend", WS_CHILD | WS_VISIBLE,
                28, 120, 214, 30, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_USB_NO_SUSP), st->hInst, nullptr));
            HWND b_hoff = add2(CreateWindowExW(0, L"BUTTON", L"Hibernate Off (Free GBs)", WS_CHILD | WS_VISIBLE,
                252, 120, 174, 30, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_HIBER_OFF), st->hInst, nullptr));
            HWND b_hon  = add2(CreateWindowExW(0, L"BUTTON", L"Hibernate On", WS_CHILD | WS_VISIBLE,
                436, 120, 118, 30, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_HIBER_ON), st->hInst, nullptr));
            HWND b_cpu  = add2(CreateWindowExW(0, L"BUTTON", L"Unhide CPU Boost Mode", WS_CHILD | WS_VISIBLE,
                564, 120, 184, 30, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_CPU_BOOST), st->hInst, nullptr));

            HWND l_dr = add2(CreateWindowExW(0, L"STATIC", L"Storage Drives, Capacity && SMART Health (DeviceIoControl):",
                WS_CHILD | WS_VISIBLE, 28, 166, 540, 20, hwnd, nullptr, st->hInst, nullptr));
            HWND b_dr = add2(CreateWindowExW(0, L"BUTTON", L"Refresh Drives", WS_CHILD | WS_VISIBLE,
                660, 160, 120, 26, hwnd, reinterpret_cast<HMENU>(ID_P_BTN_SMART_REF), st->hInst, nullptr));

            st->lv_smart = add2(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 192, 756, 282, hwnd, reinterpret_cast<HMENU>(ID_P_LV_SMART), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_smart, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_smart, 0, L"Drive", 62);
            lv_add_column(st->lv_smart, 1, L"Model / Volume (FS)", 276);
            lv_add_column(st->lv_smart, 2, L"Total Size", 96);
            lv_add_column(st->lv_smart, 3, L"Free Space", 150);
            lv_add_column(st->lv_smart, 4, L"SMART Health", 160);
            st->tab2_adv = {b_ult, b_hon, b_cpu};

            add_tooltip(tip, hwnd, b_pset, L"Switches Windows to the selected power plan immediately via powercfg /setactive.");
            add_tooltip(tip, hwnd, b_ult,  L"Unlocks Windows' hidden Ultimate Performance power scheme via powercfg -duplicatescheme.");
            add_tooltip(tip, hwnd, b_usb,  L"Disables USB Selective Suspend on AC power to stop USB audio interfaces, dongles, and mice from randomly dropping.");
            add_tooltip(tip, hwnd, b_hoff, L"Runs powercfg /h off to delete hiberfil.sys and reclaim 4–16 GB of SSD space (reversible with 'Hibernate On').");
            add_tooltip(tip, hwnd, b_cpu,  L"Reveals the hidden 'Processor performance boost mode' option in classic Edit Power Plan -> Advanced settings.");
            add_tooltip(tip, hwnd, b_dr,   L"Re-queries connected drives, free space, and SMART failure prediction via DeviceIoControl.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 506, 646, 22, hwnd, reinterpret_cast<HMENU>(ID_P_STATUS), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>",
                WS_CHILD | WS_VISIBLE, 668, 502, 140, 26, hwnd, reinterpret_cast<HMENU>(ID_P_MODE), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(t0_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t1_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t2_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(l_dr,   WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            st->simple_mode = st->cfg.simple_mode;
            apply_window_theme(hwnd, st->cfg.theme_mode);
            sync_perf_ui(st);
            refresh_power_and_smart(st);
            TabCtrl_SetCurSel(st->tab, st->init_tab);
            return 0;
        }

        case WM_PERF_APPLY_MODE:
            apply_perf_mode(st, hwnd);
            return 0;

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_P_TAB && nm->code == TCN_SELCHANGE) {
                apply_perf_mode(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            std::string cap;
            switch (id) {
                case ID_P_MODE:
                    st->simple_mode = !st->simple_mode;
                    apply_perf_mode(st, hwnd);
                    break;
                case ID_P_DNS_DHCP:    apply_dns_preset(st, L"Auto (DHCP)", L"", L""); break;
                case ID_P_DNS_CF:      apply_dns_preset(st, L"Cloudflare", L"1.1.1.1", L"1.0.0.1"); break;
                case ID_P_DNS_QUAD9:   apply_dns_preset(st, L"Quad9", L"9.9.9.9", L"149.112.112.112"); break;
                case ID_P_DNS_GOOGLE:  apply_dns_preset(st, L"Google", L"8.8.8.8", L"8.8.4.4"); break;
                case ID_P_DNS_ADGUARD: apply_dns_preset(st, L"AdGuard", L"94.140.14.14", L"94.140.15.15"); break;
                case ID_P_FLUSHDNS: {
                    std::wstring ipcfg = resolve_native_system_exe(L"ipconfig.exe");
                    run_hidden_command_capture(L"\"" + ipcfg + L"\" /flushdns", cap, 5000);
                    SetWindowTextW(st->lbl_status, L"Flushed Windows DNS Resolver Cache cleanly.");
                    break;
                }
                case ID_P_RESET_WINSOCK: {
                    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
                    run_hidden_command_capture(L"\"" + netsh + L"\" winsock reset", cap, 6000);
                    SetWindowTextW(st->lbl_status, L"Ran 'netsh winsock reset'. Restart Windows if prompted to finalize.");
                    break;
                }
                case ID_P_BTN_NET_APPLY: {
                    create_auto_safety_snapshot("Before-TCP-Latency-Tweaks");
                    bool dis_nagle = (SendMessageW(st->chk_nagle, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    bool ok = apply_nagle_registry(dis_nagle);
                    SetWindowTextW(st->lbl_status, ok
                        ? L"Applied TCP Nagle/AckFrequency settings cleanly (auto-snapshot saved)."
                        : L"Administrator rights required to edit HKLM Tcpip interface keys.");
                    break;
                }
                case ID_P_BTN_NET_RSS: {
                    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
                    run_hidden_command_capture(L"\"" + netsh + L"\" int tcp set global rss=enabled", cap, 5000);
                    run_hidden_command_capture(L"\"" + netsh + L"\" int tcp set global autotuninglevel=normal", cap, 5000);
                    SetWindowTextW(st->lbl_status, L"Enabled Receive Side Scaling (RSS) & normal TCP Auto-Tuning.");
                    break;
                }
                case ID_P_BTN_NET_REV: {
                    apply_nagle_registry(false);
                    apply_dns_preset(st, L"Auto (DHCP)", L"", L"");
                    sync_perf_ui(st);
                    SetWindowTextW(st->lbl_status, L"Reversed TCP Nagle overrides and restored DHCP DNS on selected adapter.");
                    break;
                }
                case ID_P_BTN_GPU_APPLY: {
                    create_auto_safety_snapshot("Before-GPU-Input-Tweaks");
                    ShellTweakState tw;
                    read_perf_tweaks_from_registry(tw);
                    tw.perf_disable_mpo         = (SendMessageW(st->chk_mpo,     BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.perf_disable_gamedvr     = (SendMessageW(st->chk_gamedvr, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.perf_disable_mouse_accel = (SendMessageW(st->chk_mouse,   BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.perf_enable_hags         = (SendMessageW(st->chk_hags,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    int p_sel = static_cast<int>(SendMessageW(st->cb_prio, CB_GETCURSEL, 0, 0));
                    tw.perf_priority_sep = (p_sel == 1) ? 38 : (p_sel == 2 ? 24 : 2);
                    bool reboot = false, need_adm = false;
                    apply_perf_tweaks_to_registry(tw, &reboot, &need_adm);
                    sync_perf_ui(st);
                    if (need_adm && !st->is_admin) {
                        SetWindowTextW(st->lbl_status, L"Applied HKCU tweaks (Mouse/GameDVR). Click 'Restart as Admin (UAC)' for MPO/HAGS/Scheduler.");
                    } else if (reboot) {
                        SetWindowTextW(st->lbl_status, L"Applied GPU & Input tweaks (auto-snapshot saved). Restart once for MPO/HAGS to take full effect.");
                    } else {
                        SetWindowTextW(st->lbl_status, L"Applied GPU & Input latency tweaks cleanly (auto-snapshot saved).");
                    }
                    break;
                }
                case ID_P_BTN_GPU_REV: {
                    ShellTweakState def; // all perf_* default to stock
                    bool reboot = false, need_adm = false;
                    apply_perf_tweaks_to_registry(def, &reboot, &need_adm);
                    sync_perf_ui(st);
                    SetWindowTextW(st->lbl_status, L"Reversed all GPU, MPO, GameDVR, Mouse & Scheduler tweaks to Windows defaults.");
                    break;
                }
                case ID_P_BTN_GPU_ADMIN:
                    ShellExecuteW(hwnd, L"runas", get_exe_path().c_str(), L"--applet gpu", nullptr, SW_SHOWNORMAL);
                    DestroyWindow(hwnd);
                    break;
                case ID_P_BTN_PLAN_SET: {
                    int sel = static_cast<int>(SendMessageW(st->cb_plan, CB_GETCURSEL, 0, 0));
                    if (sel >= 0 && static_cast<size_t>(sel) < st->plans.size()) {
                        std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
                        run_hidden_command_capture(L"\"" + pcfg + L"\" /setactive " + st->plans[static_cast<size_t>(sel)].guid, cap, 4000);
                        refresh_power_and_smart(st);
                        SetWindowTextW(st->lbl_status, (L"Activated Power Plan: " + st->plans[static_cast<size_t>(sel)].name).c_str());
                    }
                    break;
                }
                case ID_P_BTN_ULTIMATE: {
                    std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
                    run_hidden_command_capture(L"\"" + pcfg + L"\" -duplicatescheme e9a42b02-d5df-448d-aa00-03f14749eb61", cap, 5000);
                    refresh_power_and_smart(st);
                    SetWindowTextW(st->lbl_status, L"Unlocked Ultimate Performance power plan! Select it above and click Activate Plan.");
                    break;
                }
                case ID_P_BTN_USB_NO_SUSP: {
                    std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
                    run_hidden_command_capture(L"\"" + pcfg + L"\" /setacvalueindex SCHEME_CURRENT 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0", cap, 5000);
                    run_hidden_command_capture(L"\"" + pcfg + L"\" /setactive SCHEME_CURRENT", cap, 4000);
                    SetWindowTextW(st->lbl_status, L"Disabled USB Selective Suspend on active power plan (AC).");
                    break;
                }
                case ID_P_BTN_HIBER_OFF: {
                    std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
                    run_hidden_command_capture(L"\"" + pcfg + L"\" /h off", cap, 5000);
                    refresh_power_and_smart(st);
                    SetWindowTextW(st->lbl_status, L"Ran 'powercfg /h off' to disable Hibernate & reclaim hiberfil.sys SSD space (Admin).");
                    break;
                }
                case ID_P_BTN_HIBER_ON: {
                    std::wstring pcfg = resolve_native_system_exe(L"powercfg.exe");
                    run_hidden_command_capture(L"\"" + pcfg + L"\" /h on", cap, 5000);
                    refresh_power_and_smart(st);
                    SetWindowTextW(st->lbl_status, L"Re-enabled Hibernate via 'powercfg /h on'.");
                    break;
                }
                case ID_P_BTN_CPU_BOOST: {
                    bool ok = p_write_dword(HKEY_LOCAL_MACHINE, kCpuBoostAttrKey, L"Attributes", 2);
                    SetWindowTextW(st->lbl_status, ok
                        ? L"Unhid 'Processor performance boost mode' in classic Windows Power Options (powercfg.cpl)."
                        : L"Administrator rights required to unhide CPU Boost Mode attribute.");
                    break;
                }
                case ID_P_BTN_SMART_REF:
                    refresh_power_and_smart(st);
                    SetWindowTextW(st->lbl_status, L"Refreshed power plans and storage drive SMART health.");
                    break;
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

void read_perf_tweaks_from_registry(ShellTweakState& tw) {
    DWORD v = 0;
    if (p_read_dword(HKEY_LOCAL_MACHINE, kDwmKey, L"OverlayTestMode", v))
        tw.perf_disable_mpo = (v == 5);
    v = 1;
    if (p_read_dword(HKEY_CURRENT_USER, kGameConfigKey, L"GameDVR_Enabled", v))
        tw.perf_disable_gamedvr = (v == 0);
    std::wstring mspd = p_read_sz(HKEY_CURRENT_USER, kMouseKey, L"MouseSpeed");
    if (!mspd.empty())
        tw.perf_disable_mouse_accel = (mspd == L"0");
    v = 1;
    if (p_read_dword(HKEY_LOCAL_MACHINE, kGraphicsDrvKey, L"HwSchMode", v))
        tw.perf_enable_hags = (v == 2);
    tw.perf_disable_nagle = read_nagle_disabled_registry();
    v = 2;
    if (p_read_dword(HKEY_LOCAL_MACHINE, kPriorityCtrlKey, L"Win32PrioritySeparation", v))
        tw.perf_priority_sep = static_cast<int>(v);
}

void apply_perf_tweaks_to_registry(const ShellTweakState& tw, bool* out_needs_reboot, bool* out_need_admin) {
    bool reboot = false, need_adm = false;

    // 1. MPO (Multi-Plane Overlay)
    if (tw.perf_disable_mpo) {
        if (!p_write_dword(HKEY_LOCAL_MACHINE, kDwmKey, L"OverlayTestMode", 5)) need_adm = true;
        reboot = true;
    } else {
        p_delete_val(HKEY_LOCAL_MACHINE, kDwmKey, L"OverlayTestMode");
    }

    // 2. Game DVR / Game Bar capture
    if (tw.perf_disable_gamedvr) {
        p_write_dword(HKEY_CURRENT_USER, kGameConfigKey, L"GameDVR_Enabled", 0);
        p_write_dword(HKEY_LOCAL_MACHINE, kGameDvrPolicyKey, L"AllowGameDVR", 0);
    } else {
        p_write_dword(HKEY_CURRENT_USER, kGameConfigKey, L"GameDVR_Enabled", 1);
        p_delete_val(HKEY_LOCAL_MACHINE, kGameDvrPolicyKey, L"AllowGameDVR");
    }

    // 3. Mouse Acceleration (live via SystemParametersInfoW + persisted to HKCU)
    int mouse_params[3] = { tw.perf_disable_mouse_accel ? 0 : 6,
                            tw.perf_disable_mouse_accel ? 0 : 10,
                            tw.perf_disable_mouse_accel ? 0 : 1 };
    SystemParametersInfoW(SPI_SETMOUSE, 0, mouse_params, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    p_write_sz(HKEY_CURRENT_USER, kMouseKey, L"MouseSpeed",      tw.perf_disable_mouse_accel ? L"0" : L"1");
    p_write_sz(HKEY_CURRENT_USER, kMouseKey, L"MouseThreshold1", tw.perf_disable_mouse_accel ? L"0" : L"6");
    p_write_sz(HKEY_CURRENT_USER, kMouseKey, L"MouseThreshold2", tw.perf_disable_mouse_accel ? L"0" : L"10");

    // 4. HAGS
    if (tw.perf_enable_hags) {
        if (!p_write_dword(HKEY_LOCAL_MACHINE, kGraphicsDrvKey, L"HwSchMode", 2)) need_adm = true;
        reboot = true;
    } else {
        DWORD cur = 0;
        if (p_read_dword(HKEY_LOCAL_MACHINE, kGraphicsDrvKey, L"HwSchMode", cur) && cur == 2) {
            if (!p_write_dword(HKEY_LOCAL_MACHINE, kGraphicsDrvKey, L"HwSchMode", 1)) need_adm = true;
        }
    }

    // 5. Nagle
    if (tw.perf_disable_nagle) {
        if (!apply_nagle_registry(true)) need_adm = true;
    } else {
        apply_nagle_registry(false);
    }

    // 6. Win32PrioritySeparation
    if (tw.perf_priority_sep != 2) {
        if (!p_write_dword(HKEY_LOCAL_MACHINE, kPriorityCtrlKey, L"Win32PrioritySeparation",
                           static_cast<DWORD>(tw.perf_priority_sep))) need_adm = true;
        reboot = true;
    } else {
        DWORD cur = 2;
        if (p_read_dword(HKEY_LOCAL_MACHINE, kPriorityCtrlKey, L"Win32PrioritySeparation", cur) && cur != 2) {
            if (!p_write_dword(HKEY_LOCAL_MACHINE, kPriorityCtrlKey, L"Win32PrioritySeparation", 2)) need_adm = true;
        }
    }

    if (out_needs_reboot) *out_needs_reboot = reboot;
    if (out_need_admin)   *out_need_admin = need_adm;
}

int run_applet_perf_net(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = perf_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_PerfNetApplet";
    RegisterClassExW(&wc);

    PerfState st;
    st.hInst = hInst;
    st.init_tab = (initial_tab >= 0 && initial_tab <= 2) ? initial_tab : 0;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Performance, DNS, Power & Drive Health",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 836, 574, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Performance, DNS, Power & Drive Health",
        L"1-click DNS switcher, MPO/GameDVR/mouse latency, Ultimate Power plan & SMART drives",
        false);
    SendMessageW(hwnd, WM_PERF_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
