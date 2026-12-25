#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/shells.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

namespace w32b {

namespace {

const wchar_t* kClsidWin11Ctx     = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32";
const wchar_t* kClsidWin11CtxRoot = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}";
const wchar_t* kExplorerAdv       = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
const wchar_t* kExplorerSearch    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Search";
const wchar_t* kPoliciesExplorer  = L"Software\\Policies\\Microsoft\\Windows\\Explorer";
const wchar_t* kPoliciesPers      = L"SOFTWARE\\Policies\\Microsoft\\Windows\\Personalization";
const wchar_t* kPoliciesAI        = L"Software\\Policies\\Microsoft\\Windows\\WindowsAI";
const wchar_t* kWinlogonHkcu      = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";

// Win11 Annoyance Fix Registry Keys (100% Reversible)
const wchar_t* kUcpdServiceKey    = L"SYSTEM\\CurrentControlSet\\Services\\UCPD";
const wchar_t* kLanmanParams      = L"SYSTEM\\CurrentControlSet\\Services\\LanmanWorkstation\\Parameters";
const wchar_t* kLanmanPolicy      = L"SOFTWARE\\Policies\\Microsoft\\Windows\\LanmanWorkstation";
const wchar_t* kPoliciesSystem    = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Policies\\System";
const wchar_t* kPoliciesAttach    = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Attachments";
const wchar_t* kPoliciesAssoc     = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Associations";
const wchar_t* kZoneIntranet      = L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings\\Zones\\1";
const wchar_t* kContentDelivery   = L"Software\\Microsoft\\Windows\\CurrentVersion\\ContentDeliveryManager";
const wchar_t* kUserProfileEng    = L"Software\\Microsoft\\Windows\\CurrentVersion\\UserProfileEngagement";
const wchar_t* kDataCollection    = L"SOFTWARE\\Policies\\Microsoft\\Windows\\DataCollection";
const wchar_t* kAdvertisingInfo   = L"Software\\Microsoft\\Windows\\CurrentVersion\\AdvertisingInfo";
const wchar_t* kPrivacyKey        = L"Software\\Microsoft\\Windows\\CurrentVersion\\Privacy";
const wchar_t* kExplorerHklm      = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer";
const wchar_t* kSystemPolicyHklm  = L"SOFTWARE\\Policies\\Microsoft\\Windows\\System";
const wchar_t* kWuPolicyHklm      = L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate";
const wchar_t* kSessionPowerKey   = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power";
const wchar_t* kLowRiskExts       = L".exe;.msi;.msp;.bat;.cmd;.com;.vbs;.ps1;.zip;.7z;.rar;.iso;.lnk;.reg;.scr;.cpl;.msc";

// Disk, NTFS & Network I/O Tweak Registry Keys (100% Reversible)
const wchar_t* kFileSystemKey     = L"SYSTEM\\CurrentControlSet\\Control\\FileSystem";
const wchar_t* kMmcssProfileKey   = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Multimedia\\SystemProfile";
const wchar_t* kMemoryMgmtKey     = L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Memory Management";

bool read_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& out_val) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return false;
    DWORD cb = sizeof(out_val), type = 0;
    bool ok = (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out_val), &cb) == ERROR_SUCCESS &&
               type == REG_DWORD);
    RegCloseKey(hk);
    return ok;
}

bool write_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    bool ok = (RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val)) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

std::wstring read_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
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

bool write_sz(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    DWORD cb = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    bool ok = (RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

void delete_reg_value(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
        RegDeleteValueW(hk, name);
        RegCloseKey(hk);
    }
}

bool enable_and_start_service(const wchar_t* svc_name) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    bool ok = false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_CHANGE_CONFIG | SERVICE_START);
    if (svc) {
        ok = (ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_AUTO_START, SERVICE_NO_CHANGE,
                                   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) != FALSE);
        StartServiceW(svc, 0, nullptr);
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return ok;
}

bool disable_and_stop_service(const wchar_t* svc_name) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    bool ok = false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_CHANGE_CONFIG | SERVICE_STOP);
    if (svc) {
        ok = (ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_DISABLED, SERVICE_NO_CHANGE,
                                   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) != FALSE);
        SERVICE_STATUS st = {};
        ControlService(svc, SERVICE_CONTROL_STOP, &st);
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return ok;
}

bool is_service_disabled(const wchar_t* svc_name) {
    std::wstring key = std::wstring(L"SYSTEM\\CurrentControlSet\\Services\\") + svc_name;
    DWORD start_t = 0;
    return read_dword(HKEY_LOCAL_MACHINE, key.c_str(), L"Start", start_t) && start_t == SERVICE_DISABLED;
}

bool reg_key_exists(HKEY root, const wchar_t* subkey) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) == ERROR_SUCCESS) {
        RegCloseKey(hk);
        return true;
    }
    return false;
}

std::wstring expand_env_path_wow64_aware(const std::string& pattern_utf8) {
    if (pattern_utf8.empty()) return {};
    std::wstring pat = utf8_to_wide(pattern_utf8);
    // On 32-bit WOW64, also probe native 64-bit ProgramFiles via %ProgramW6432%
    wchar_t expanded[MAX_PATH * 2] = {};
    if (ExpandEnvironmentStringsW(pat.c_str(), expanded, MAX_PATH * 2) > 0) {
        if (GetFileAttributesW(expanded) != INVALID_FILE_ATTRIBUTES) {
            return expanded;
        }
    }
    if (is_running_under_wow64()) {
        std::wstring alt = pat;
        size_t pos = alt.find(L"%ProgramFiles%");
        if (pos != std::wstring::npos) {
            alt.replace(pos, 14, L"%ProgramW6432%");
            if (ExpandEnvironmentStringsW(alt.c_str(), expanded, MAX_PATH * 2) > 0) {
                if (GetFileAttributesW(expanded) != INVALID_FILE_ATTRIBUTES) {
                    return expanded;
                }
            }
        }
    }
    return {};
}

bool is_process_running_name(const std::string& proc_utf8) {
    if (proc_utf8.empty()) return false;
    std::wstring target = utf8_to_wide(proc_utf8);
    for (auto& c : target) c = static_cast<wchar_t>(towlower(c));

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring cur = pe.szExeFile;
            for (auto& c : cur) c = static_cast<wchar_t>(towlower(c));
            if (cur == target) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

void restart_explorer_shell() {
    std::string cap;
    std::wstring tk = resolve_native_system_exe(L"taskkill.exe");
    run_hidden_command_capture(L"\"" + tk + L"\" /F /IM explorer.exe", cap, 5000);
    Sleep(350);
    launch_shell_command(L"explorer.exe");
}

enum TsCtrl {
    ID_TS_TAB = 6101,
    // Tab 0: Classic Tweaks
    ID_TW_CTX_MENU = 6110,
    ID_TW_FILE_EXT = 6111,
    ID_TW_HIDDEN = 6112,
    ID_TW_LOCKSCR = 6113,
    ID_TW_RECALL = 6114,
    ID_TW_BING = 6115,
    ID_TW_CLOCK_SEC = 6116,
    ID_TW_AERO_SHAKE = 6117,
    ID_TW_APPLY = 6118,
    ID_TW_RESTART_EXP = 6119,
    ID_TW_RESET_DEF = 6120,
    // Tab 1: Win11 Annoyances & Fixes (100% Reversible)
    ID_FIX_UCPD = 6160,
    ID_FIX_SMB_SHARING = 6161,
    ID_FIX_OPEN_WARN = 6162,
    ID_FIX_ADS_TIPS = 6163,
    ID_FIX_TELEMETRY = 6164,
    ID_FIX_SMARTSCREEN = 6165,
    ID_FIX_WU_DRIVERS = 6166,
    ID_FIX_FAST_START = 6167,
    ID_FIX_APPLY = 6170,
    ID_FIX_REVERSE_ALL = 6171,
    ID_FIX_ADMIN_UAC = 6172,
    // Tab 2: Disk & Network I/O Tweaks (100% Reversible)
    ID_IO_LAST_ACCESS = 6180,
    ID_IO_8DOT3 = 6181,
    ID_IO_NTFS_MEM = 6182,
    ID_IO_LONG_PATHS = 6183,
    ID_IO_WSEARCH = 6184,
    ID_IO_SYSMAIN = 6185,
    ID_IO_NET_THROTTLE = 6186,
    ID_IO_PAGING_EXEC = 6187,
    ID_IO_APPLY = 6190,
    ID_IO_REVERSE_ALL = 6191,
    ID_IO_ADMIN_UAC = 6192,
    // Tab 3: Multi-Shell Bridge
    ID_SH_LIST = 6130,
    ID_SH_CUSTOM_EDIT = 6131,
    ID_SH_CUSTOM_BROWSE = 6132,
    ID_SH_CUSTOM_SAVE = 6133,
    ID_SH_SET_PREF = 6134,
    ID_SH_LAUNCH = 6135,
    ID_SH_SET_LOGIN = 6136,
    ID_SH_RESET_LOGIN = 6137,
    ID_SH_CLASSIC_PROF = 6138,
    ID_SH_WEBSITE = 6139,
    ID_SH_REFRESH = 6140,
    ID_SH_LBL_ACTIVE = 6141,
    ID_TS_STATUS = 6150,
};

struct DetectedShellRow {
    std::string id;
    std::wstring name;
    std::wstring category;
    std::wstring status;
    std::wstring exe_path;
    std::wstring config_args;
    std::wstring website;
    std::wstring description;
    bool installed = false;
    bool running = false;
};

struct TsState {
    HINSTANCE hInst = nullptr;
    int init_tab = 0;
    UserConfig cfg;
    bool simple_mode = true;
    bool is_admin = false;
    HWND tab = nullptr;
    HWND lbl_status = nullptr;
    HWND btn_mode = nullptr;

    // Tab 0 controls (Classic Explorer Tweaks)
    std::vector<HWND> tab0_ctrls;
    std::vector<HWND> tab0_adv_ctrls;
    HWND chk_ctx = nullptr;
    HWND chk_ext = nullptr;
    HWND chk_hid = nullptr;
    HWND chk_lock = nullptr;
    HWND chk_recall = nullptr;
    HWND chk_bing = nullptr;
    HWND chk_sec = nullptr;
    HWND chk_shake = nullptr;
    HWND btn_tw_apply = nullptr;
    HWND btn_tw_rexp = nullptr;
    HWND btn_tw_rdef = nullptr;

    // Tab 1 controls (Win11 Annoyances & Fixes)
    std::vector<HWND> tab1_ctrls;
    std::vector<HWND> tab1_adv_ctrls;
    HWND chk_ucpd = nullptr;
    HWND chk_smb = nullptr;
    HWND chk_openwarn = nullptr;
    HWND chk_ads = nullptr;
    HWND chk_telem = nullptr;
    HWND chk_smart = nullptr;
    HWND chk_wudrv = nullptr;
    HWND chk_fastboot = nullptr;
    HWND btn_fix_apply = nullptr;
    HWND btn_fix_reverse = nullptr;
    HWND btn_fix_admin = nullptr;

    // Tab 2 controls (Disk & Network I/O Tweaks)
    std::vector<HWND> tab2_ctrls;
    std::vector<HWND> tab2_adv_ctrls;
    HWND chk_io_lastacc = nullptr;
    HWND chk_io_8dot3 = nullptr;
    HWND chk_io_ntfsmem = nullptr;
    HWND chk_io_longpath = nullptr;
    HWND chk_io_wsearch = nullptr;
    HWND chk_io_sysmain = nullptr;
    HWND chk_io_netthrot = nullptr;
    HWND chk_io_pageexec = nullptr;
    HWND btn_io_apply = nullptr;
    HWND btn_io_reverse = nullptr;
    HWND btn_io_admin = nullptr;

    // Tab 3 controls (Multi-Shell Bridge)
    std::vector<HWND> tab3_ctrls;
    std::vector<HWND> tab3_adv_ctrls;
    HWND lbl_active_shell = nullptr;
    HWND lv_shells = nullptr;
    HWND edit_custom = nullptr;
    HWND btn_sh_launch = nullptr;
    HWND btn_sh_web = nullptr;
    HWND btn_sh_ref = nullptr;
    std::vector<DetectedShellRow> shells;
};

constexpr int ID_TS_MODE_TOGGLE = 7299;
constexpr UINT WM_TS_APPLY_MODE = WM_APP + 92;

void apply_ts_view_mode(TsState* st, HWND hwnd) {
    const int y0 = kProHeaderH;
    int idx = TabCtrl_GetCurSel(st->tab);
    if (idx < 0) idx = 0;

    auto in_vec = [](const std::vector<HWND>& v, HWND h) {
        for (HWND x : v) if (x == h) return true;
        return false;
    };

    for (HWND h : st->tab0_ctrls) {
        bool show = (idx == 0) && (!st->simple_mode || !in_vec(st->tab0_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab1_ctrls) {
        bool show = (idx == 1) && (!st->simple_mode || !in_vec(st->tab1_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab2_ctrls) {
        bool show = (idx == 2) && (!st->simple_mode || !in_vec(st->tab2_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab3_ctrls) {
        bool show = (idx == 3) && (!st->simple_mode || !in_vec(st->tab3_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }

    if (st->simple_mode) {
        SetWindowTextW(st->btn_mode, L"Advanced >>");
        // Tab 0 (5 safest everyday Explorer tweaks)
        SetWindowPos(st->chk_ctx,      nullptr, 28, y0 + 82,  740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ext,      nullptr, 28, y0 + 118, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_hid,      nullptr, 28, y0 + 154, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_recall,   nullptr, 28, y0 + 190, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_bing,     nullptr, 28, y0 + 226, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_apply, nullptr, 28,  y0 + 276, 185, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rexp,  nullptr, 224, y0 + 276, 150, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rdef,  nullptr, 386, y0 + 276, 210, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 1 (5 biggest everyday Win11 annoyance fixes)
        SetWindowPos(st->chk_ucpd,       nullptr, 28, y0 + 84,  754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_smb,        nullptr, 28, y0 + 122, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_openwarn,   nullptr, 28, y0 + 160, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ads,        nullptr, 28, y0 + 198, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_telem,      nullptr, 28, y0 + 236, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_fix_apply,  nullptr, 28,  y0 + 292, 188, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_fix_reverse,nullptr, 228, y0 + 292, 232, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_fix_admin)
            SetWindowPos(st->btn_fix_admin, nullptr, 472, y0 + 292, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 2 (5 safest everyday Disk & NTFS I/O tweaks)
        SetWindowPos(st->chk_io_lastacc,  nullptr, 28, y0 + 84,  754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_8dot3,    nullptr, 28, y0 + 122, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_ntfsmem,  nullptr, 28, y0 + 160, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_longpath, nullptr, 28, y0 + 198, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_wsearch,  nullptr, 28, y0 + 236, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_io_apply,    nullptr, 28,  y0 + 292, 188, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_io_reverse,  nullptr, 228, y0 + 292, 232, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_io_admin)
            SetWindowPos(st->btn_io_admin, nullptr, 472, y0 + 292, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 3 (detected shells + 3 friendly buttons)
        SetWindowPos(st->lv_shells,     nullptr, 28,  y0 + 92,  764, 326, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_launch, nullptr, 28,  y0 + 432, 185, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_web,    nullptr, 224, y0 + 432, 200, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_ref,    nullptr, 434, y0 + 432, 120, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->btn_mode, L"Simple View <<");
        // Tab 0 (all 8 Explorer tweaks)
        SetWindowPos(st->chk_ctx,      nullptr, 28, y0 + 82,  740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ext,      nullptr, 28, y0 + 114, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_hid,      nullptr, 28, y0 + 146, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_lock,     nullptr, 28, y0 + 178, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_recall,   nullptr, 28, y0 + 210, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_bing,     nullptr, 28, y0 + 242, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_sec,      nullptr, 28, y0 + 274, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_shake,    nullptr, 28, y0 + 306, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_apply, nullptr, 28,  y0 + 356, 175, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rexp,  nullptr, 214, y0 + 356, 145, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rdef,  nullptr, 370, y0 + 356, 205, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 1 (all 8 Win11 annoyance fixes)
        SetWindowPos(st->chk_ucpd,       nullptr, 28, y0 + 80,  754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_smb,        nullptr, 28, y0 + 112, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_openwarn,   nullptr, 28, y0 + 144, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ads,        nullptr, 28, y0 + 176, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_telem,      nullptr, 28, y0 + 208, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_smart,      nullptr, 28, y0 + 240, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_wudrv,      nullptr, 28, y0 + 272, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_fastboot,   nullptr, 28, y0 + 304, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_fix_apply,  nullptr, 28,  y0 + 352, 188, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_fix_reverse,nullptr, 228, y0 + 352, 232, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_fix_admin)
            SetWindowPos(st->btn_fix_admin, nullptr, 472, y0 + 352, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 2 (all 8 Disk & Network I/O tweaks)
        SetWindowPos(st->chk_io_lastacc,  nullptr, 28, y0 + 80,  754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_8dot3,    nullptr, 28, y0 + 112, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_ntfsmem,  nullptr, 28, y0 + 144, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_longpath, nullptr, 28, y0 + 176, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_wsearch,  nullptr, 28, y0 + 208, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_sysmain,  nullptr, 28, y0 + 240, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_netthrot, nullptr, 28, y0 + 272, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_io_pageexec, nullptr, 28, y0 + 304, 754, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_io_apply,    nullptr, 28,  y0 + 352, 188, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_io_reverse,  nullptr, 228, y0 + 352, 232, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        if (st->btn_io_admin)
            SetWindowPos(st->btn_io_admin, nullptr, 472, y0 + 352, 178, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Tab 3 (Custom .exe + HKCU Winlogon Shell + Classic Desktop Profile)
        SetWindowPos(st->lv_shells,     nullptr, 28,  y0 + 92,  764, 240, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_launch, nullptr, 184, y0 + 378, 152, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_ref,    nullptr, 684, y0 + 378, 108, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_web,    nullptr, 378, y0 + 418, 200, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void sync_tweaks_ui(TsState* st) {
    ShellTweakState tw = read_shell_tweaks_from_registry();
    SendMessageW(st->chk_ctx,        BM_SETCHECK, tw.classic_context_menu ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_ext,        BM_SETCHECK, tw.show_file_extensions ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_hid,        BM_SETCHECK, tw.show_hidden_files ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_lock,       BM_SETCHECK, tw.disable_lock_screen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_recall,     BM_SETCHECK, tw.disable_recall_ai ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_bing,       BM_SETCHECK, tw.disable_bing_start_search ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_sec,        BM_SETCHECK, tw.show_clock_seconds ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_shake,      BM_SETCHECK, tw.disable_aero_shake ? BST_CHECKED : BST_UNCHECKED, 0);

    SendMessageW(st->chk_ucpd,       BM_SETCHECK, tw.disable_ucpd_driver ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_smb,        BM_SETCHECK, tw.fix_win11_smb_sharing ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_openwarn,   BM_SETCHECK, tw.disable_open_file_warning ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_ads,        BM_SETCHECK, tw.disable_win11_ads_tips ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_telem,      BM_SETCHECK, tw.disable_telemetry_nags ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_smart,      BM_SETCHECK, tw.disable_smartscreen_nag ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_wudrv,      BM_SETCHECK, tw.disable_wu_driver_updates ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_fastboot,   BM_SETCHECK, tw.disable_fast_startup ? BST_CHECKED : BST_UNCHECKED, 0);

    SendMessageW(st->chk_io_lastacc, BM_SETCHECK, tw.io_disable_last_access ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_8dot3,   BM_SETCHECK, tw.io_disable_8dot3 ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_ntfsmem, BM_SETCHECK, tw.io_ntfs_mem_usage ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_longpath,BM_SETCHECK, tw.io_long_paths ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_wsearch, BM_SETCHECK, tw.io_disable_wsearch ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_sysmain, BM_SETCHECK, tw.io_disable_sysmain ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_netthrot,BM_SETCHECK, tw.io_disable_net_throttle ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_io_pageexec,BM_SETCHECK, tw.io_disable_paging_exec ? BST_CHECKED : BST_UNCHECKED, 0);
}

void refresh_shells(TsState* st) {
    ListView_DeleteAllItems(st->lv_shells);
    st->shells.clear();

    int installed_cnt = 0;
    int running_cnt = 0;

    for (const auto& s : known_shells()) {
        DetectedShellRow row;
        row.id = s.id;
        row.name = utf8_to_wide(s.display_name);
        row.category = utf8_to_wide(shell_category_name(s.category));
        row.config_args = utf8_to_wide(s.config_args);
        row.website = utf8_to_wide(s.website);
        row.description = utf8_to_wide(s.description);

        row.exe_path = expand_env_path_wow64_aware(s.probe_path_1);
        if (row.exe_path.empty() && s.probe_path_2 && s.probe_path_2[0]) {
            row.exe_path = expand_env_path_wow64_aware(s.probe_path_2);
        }
        row.installed = !row.exe_path.empty();
        bool proc_is_explorer = (std::string(s.process_name) == "explorer.exe");
        row.running = proc_is_explorer ? (row.installed && is_process_running_name(s.process_name))
                                       : is_process_running_name(s.process_name);

        if (row.running) { row.status = L"RUNNING"; ++running_cnt; ++installed_cnt; }
        else if (row.installed) { row.status = L"Installed"; ++installed_cnt; }
        else { row.status = L"Not Installed"; }

        if (st->cfg.preferred_shell_id == row.id) {
            row.status += L" [Preferred]";
        }

        size_t idx = st->shells.size();
        st->shells.push_back(row);
        lv_add_row(st->lv_shells, {
            row.name,
            row.category,
            row.status,
            row.exe_path.empty() ? L"(Not detected — click Visit Website or browse custom .exe)" : row.exe_path
        }, static_cast<LPARAM>(idx));
    }

    // Add Custom Shell row so ANY third-party shell works!
    {
        DetectedShellRow custom;
        custom.id = "custom";
        custom.name = L"Custom Shell (.exe)";
        custom.category = L"User-Defined Shell";
        custom.exe_path = utf8_to_wide(st->cfg.custom_shell_path);
        custom.installed = !custom.exe_path.empty() &&
                           (GetFileAttributesW(custom.exe_path.c_str()) != INVALID_FILE_ATTRIBUTES);
        custom.status = custom.installed ? L"Configured" : L"Not Set";
        if (st->cfg.preferred_shell_id == "custom") custom.status += L" [Preferred]";
        custom.description = L"Any custom third-party Start Menu, taskbar, or full Windows shell executable.";

        size_t idx = st->shells.size();
        st->shells.push_back(custom);
        lv_add_row(st->lv_shells, {
            custom.name,
            custom.category,
            custom.status,
            custom.exe_path.empty() ? L"(Browse any .exe below to register your own shell)" : custom.exe_path
        }, static_cast<LPARAM>(idx));
    }

    std::wstring login_shell = read_sz(HKEY_CURRENT_USER, kWinlogonHkcu, L"Shell");
    if (login_shell.empty()) login_shell = L"explorer.exe (Windows Default)";
    std::wstring pref = st->cfg.preferred_shell_id.empty() ? L"Auto-Detect" : utf8_to_wide(st->cfg.preferred_shell_id);
    std::wstring summary = L"Preferred Companion Shell: " + pref +
                           L"   |   HKCU Login Shell: " + login_shell +
                           L"   |   Detected: " + std::to_wstring(installed_cnt) +
                           L" (" + std::to_wstring(running_cnt) + L" running)";
    SetWindowTextW(st->lbl_active_shell, summary.c_str());
}

void apply_explorer_tweaks_only(const ShellTweakState& tw) {
    if (tw.classic_context_menu) {
        write_sz(HKEY_CURRENT_USER, kClsidWin11Ctx, nullptr, L"");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kClsidWin11CtxRoot);
    }

    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"HideFileExt", tw.show_file_extensions ? 0 : 1);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"Hidden", tw.show_hidden_files ? 1 : 2);
    write_dword(HKEY_LOCAL_MACHINE, kPoliciesPers, L"NoLockScreen", tw.disable_lock_screen ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kPoliciesAI, L"DisableAIDataAnalysis", tw.disable_recall_ai ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kPoliciesExplorer, L"DisableSearchBoxSuggestions", tw.disable_bing_start_search ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kExplorerSearch, L"BingSearchEnabled", tw.disable_bing_start_search ? 0 : 1);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"ShowSecondsInSystemClock", tw.show_clock_seconds ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"DisallowShaking", tw.disable_aero_shake ? 1 : 0);
}

void apply_win11_annoyances_only(const ShellTweakState& tw, bool* out_needs_reboot, bool* out_need_admin) {
    bool reboot = false;
    bool need_adm = false;
    std::wstring schtasks = resolve_native_system_exe(L"schtasks.exe");
    std::string cap;

    // 1. ucpd.sys (User Choice Protection Driver) + "\Microsoft\Windows\AppxDeploymentClient\UCPD velocity"
    if (tw.disable_ucpd_driver) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kUcpdServiceKey, L"Start", 4)) need_adm = true;
        run_hidden_command_capture(
            L"\"" + schtasks + L"\" /Change /Disable /TN \"\\Microsoft\\Windows\\AppxDeploymentClient\\UCPD velocity\"",
            cap, 6000);
        reboot = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kUcpdServiceKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kUcpdServiceKey, L"Start", 1)) need_adm = true;
        }
        run_hidden_command_capture(
            L"\"" + schtasks + L"\" /Change /Enable /TN \"\\Microsoft\\Windows\\AppxDeploymentClient\\UCPD velocity\"",
            cap, 6000);
    }

    // 2. Windows 11 24H2+ Network Sharing / NAS / SMB Guest Access & Signing Fix
    if (tw.fix_win11_smb_sharing) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kLanmanParams, L"AllowInsecureGuestAuth", 1)) need_adm = true;
        if (!write_dword(HKEY_LOCAL_MACHINE, kLanmanParams, L"RequireSecuritySignature", 0)) need_adm = true;
        write_dword(HKEY_LOCAL_MACHINE, kLanmanPolicy, L"AllowInsecureGuestAuth", 1);
        write_dword(HKEY_LOCAL_MACHINE, kPoliciesSystem, L"EnableLinkedConnections", 1);
        enable_and_start_service(L"FDResPub");
        enable_and_start_service(L"fdPHost");
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kLanmanParams)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kLanmanParams, L"AllowInsecureGuestAuth", 0)) need_adm = true;
            delete_reg_value(HKEY_LOCAL_MACHINE, kLanmanParams, L"RequireSecuritySignature");
        }
        delete_reg_value(HKEY_LOCAL_MACHINE, kLanmanPolicy, L"AllowInsecureGuestAuth");
        delete_reg_value(HKEY_LOCAL_MACHINE, kPoliciesSystem, L"EnableLinkedConnections");
    }

    // 3. Open File — Security Warning (Mark of the Web Zone.Identifier + LowRiskFileTypes + Intranet UNC)
    if (tw.disable_open_file_warning) {
        write_dword(HKEY_CURRENT_USER, kPoliciesAttach, L"SaveZoneInformation", 1);
        write_sz(HKEY_CURRENT_USER, kPoliciesAssoc, L"LowRiskFileTypes", kLowRiskExts);
        write_dword(HKEY_CURRENT_USER, kZoneIntranet, L"1806", 0);
    } else {
        delete_reg_value(HKEY_CURRENT_USER, kPoliciesAttach, L"SaveZoneInformation");
        delete_reg_value(HKEY_CURRENT_USER, kPoliciesAssoc, L"LowRiskFileTypes");
        write_dword(HKEY_CURRENT_USER, kZoneIntranet, L"1806", 1);
    }

    // 4. Windows 11 Ads, Tips, Suggested Apps & "Finish setting up your device" (SCOOBE) nag
    static const wchar_t* kCdmKeys[] = {
        L"SubscribedContent-338388Enabled",
        L"SubscribedContent-338389Enabled",
        L"SubscribedContent-338393Enabled",
        L"SubscribedContent-353694Enabled",
        L"SubscribedContent-353696Enabled",
        L"SoftLandingEnabled",
        L"SilentInstalledAppsEnabled",
        L"SystemPaneSuggestionsEnabled",
    };
    DWORD cdm_val = tw.disable_win11_ads_tips ? 0 : 1;
    for (const wchar_t* k : kCdmKeys) {
        write_dword(HKEY_CURRENT_USER, kContentDelivery, k, cdm_val);
    }
    write_dword(HKEY_CURRENT_USER, kUserProfileEng, L"ScoobeSystemSettingEnabled", cdm_val);

    // 5. Telemetry & Advertising ID / Tailored Experiences
    if (tw.disable_telemetry_nags) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kDataCollection, L"AllowTelemetry", 0)) need_adm = true;
        write_dword(HKEY_CURRENT_USER, kAdvertisingInfo, L"Enabled", 0);
        write_dword(HKEY_CURRENT_USER, kPrivacyKey, L"TailoredExperiencesWithDiagnosticDataEnabled", 0);
    } else {
        delete_reg_value(HKEY_LOCAL_MACHINE, kDataCollection, L"AllowTelemetry");
        write_dword(HKEY_CURRENT_USER, kAdvertisingInfo, L"Enabled", 1);
        write_dword(HKEY_CURRENT_USER, kPrivacyKey, L"TailoredExperiencesWithDiagnosticDataEnabled", 1);
    }

    // 6. SmartScreen "Windows protected your PC" Nag (Advanced)
    if (tw.disable_smartscreen_nag) {
        if (!write_sz(HKEY_LOCAL_MACHINE, kExplorerHklm, L"SmartScreenEnabled", L"Off")) need_adm = true;
        if (!write_dword(HKEY_LOCAL_MACHINE, kSystemPolicyHklm, L"EnableSmartScreen", 0)) need_adm = true;
    } else {
        write_sz(HKEY_LOCAL_MACHINE, kExplorerHklm, L"SmartScreenEnabled", L"Warn");
        delete_reg_value(HKEY_LOCAL_MACHINE, kSystemPolicyHklm, L"EnableSmartScreen");
    }

    // 7. Stop Windows Update from Overwriting Hardware Drivers (Advanced)
    if (tw.disable_wu_driver_updates) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kWuPolicyHklm, L"ExcludeWUDriversInQualityUpdate", 1)) need_adm = true;
    } else {
        delete_reg_value(HKEY_LOCAL_MACHINE, kWuPolicyHklm, L"ExcludeWUDriversInQualityUpdate");
    }

    // 8. Disable Fast Startup / Hibernation Lock (Advanced)
    if (tw.disable_fast_startup) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kSessionPowerKey, L"HiberbootEnabled", 0)) need_adm = true;
    } else {
        write_dword(HKEY_LOCAL_MACHINE, kSessionPowerKey, L"HiberbootEnabled", 1);
    }

    if (out_needs_reboot) *out_needs_reboot = reboot;
    if (out_need_admin)   *out_need_admin = need_adm;
}

void apply_io_tweaks_only(const ShellTweakState& tw, bool* out_needs_reboot, bool* out_need_admin) {
    bool reboot = false;
    bool need_adm = false;

    // 1. Disable NTFS Last Access Time updates (reduces redundant metadata writes on SSD/HDD)
    if (tw.io_disable_last_access) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisableLastAccessUpdate", 0x80000001UL)) need_adm = true;
        reboot = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kFileSystemKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisableLastAccessUpdate", 0x80000002UL)) need_adm = true;
        }
    }

    // 2. Disable Legacy 8.3 DOS Short Filename Creation (faster large directories & installs)
    if (tw.io_disable_8dot3) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisable8dot3NameCreation", 1)) need_adm = true;
        reboot = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kFileSystemKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisable8dot3NameCreation", 2)) need_adm = true;
        }
    }

    // 3. Increase NTFS Memory Usage Cache (speeds up metadata lookups on systems with >=4 GB RAM)
    if (tw.io_ntfs_mem_usage) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsMemoryUsage", 2)) need_adm = true;
        reboot = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kFileSystemKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsMemoryUsage", 1)) need_adm = true;
        }
    }

    // 4. Enable Win32 Long File Paths (>260 chars — removes MAX_PATH I/O failures)
    if (tw.io_long_paths) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"LongPathsEnabled", 1)) need_adm = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kFileSystemKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"LongPathsEnabled", 0)) need_adm = true;
        }
    }

    // 5. Disable Windows Search Indexer (WSearch — stops constant background disk thrashing)
    if (tw.io_disable_wsearch) {
        if (!disable_and_stop_service(L"WSearch")) {
            if (reg_key_exists(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\WSearch")) need_adm = true;
        }
    } else {
        if (is_service_disabled(L"WSearch")) {
            if (!enable_and_start_service(L"WSearch")) need_adm = true;
        }
    }

    // 6. Disable SysMain / Superfetch (Advanced — stops background prefetch disk I/O spikes)
    if (tw.io_disable_sysmain) {
        if (!disable_and_stop_service(L"SysMain")) {
            if (reg_key_exists(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\SysMain")) need_adm = true;
        }
    } else {
        if (is_service_disabled(L"SysMain")) {
            if (!enable_and_start_service(L"SysMain")) need_adm = true;
        }
    }

    // 7. Disable Network Throttling Index (Advanced — removes MMCSS 10-packet/ms LAN throttle)
    if (tw.io_disable_net_throttle) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kMmcssProfileKey, L"NetworkThrottlingIndex", 0xFFFFFFFFUL)) need_adm = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kMmcssProfileKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kMmcssProfileKey, L"NetworkThrottlingIndex", 10)) need_adm = true;
        }
    }

    // 8. Disable Paging Executive (Advanced — keeps kernel/drivers in RAM instead of pagefile)
    if (tw.io_disable_paging_exec) {
        if (!write_dword(HKEY_LOCAL_MACHINE, kMemoryMgmtKey, L"DisablePagingExecutive", 1)) need_adm = true;
        reboot = true;
    } else {
        if (reg_key_exists(HKEY_LOCAL_MACHINE, kMemoryMgmtKey)) {
            if (!write_dword(HKEY_LOCAL_MACHINE, kMemoryMgmtKey, L"DisablePagingExecutive", 0)) need_adm = true;
        }
    }

    if (out_needs_reboot) *out_needs_reboot = reboot;
    if (out_need_admin)   *out_need_admin = need_adm;
}

LRESULT CALLBACK ts_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<TsState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<TsState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->cfg = load_config_file(get_config_path_utf8());
            st->is_admin = (IsUserAnAdmin() != FALSE);

            HWND tip = create_tooltip(st->hInst, hwnd);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 10, 796, 488, hwnd, reinterpret_cast<HMENU>(ID_TS_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. Classic Tweaks");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. Win11 Fixes");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"3. Disk && Network I/O");
            TabCtrl_InsertItem(st->tab, 2, &ti);
            ti.pszText = const_cast<wchar_t*>(L"4. Multi-Shell Bridge");
            TabCtrl_InsertItem(st->tab, 3, &ti);

            // ---------------- TAB 0: Classic Tweaks ----------------
            auto add0 = [&](HWND h) { st->tab0_ctrls.push_back(h); return h; };
            HWND t0_hdr = add0(CreateWindowExW(0, L"STATIC",
                L"One-click registry tweaks for a fast, classic, zero-bloat Windows desktop (100% reversible):",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_ctx    = add0(CreateWindowExW(0, L"BUTTON", L"Restore Classic Right-Click Context Menu on Windows 11 (removes 'Show more options')",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 82, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_CTX_MENU), st->hInst, nullptr));
            st->chk_ext    = add0(CreateWindowExW(0, L"BUTTON", L"Always Show File Name Extensions in File Explorer (.exe, .txt, .png)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 114, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_FILE_EXT), st->hInst, nullptr));
            st->chk_hid    = add0(CreateWindowExW(0, L"BUTTON", L"Show Hidden Files && Folders in File Explorer",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 146, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_HIDDEN), st->hInst, nullptr));
            st->chk_lock   = add0(CreateWindowExW(0, L"BUTTON", L"Disable Windows Lock Screen Curtain (go straight to password prompt — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 178, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_LOCKSCR), st->hInst, nullptr));
            st->chk_recall = add0(CreateWindowExW(0, L"BUTTON", L"Disable Windows Recall AI Screen Snapshots (Privacy Policy)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 210, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_RECALL), st->hInst, nullptr));
            st->chk_bing   = add0(CreateWindowExW(0, L"BUTTON", L"Disable Bing Web Search Suggestions in Windows Start Menu",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 242, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_BING), st->hInst, nullptr));
            st->chk_sec    = add0(CreateWindowExW(0, L"BUTTON", L"Show Seconds in the Taskbar Clock",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 274, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_CLOCK_SEC), st->hInst, nullptr));
            st->chk_shake  = add0(CreateWindowExW(0, L"BUTTON", L"Disable Aero Shake (prevent accidentally minimizing windows when dragging)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 306, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_AERO_SHAKE), st->hInst, nullptr));

            st->btn_tw_apply = add0(CreateWindowExW(0, L"BUTTON", L"Apply Selected Tweaks",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 356, 175, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_APPLY), st->hInst, nullptr));
            st->btn_tw_rexp  = add0(CreateWindowExW(0, L"BUTTON", L"Restart Explorer",
                WS_CHILD | WS_VISIBLE, 214, 356, 145, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_RESTART_EXP), st->hInst, nullptr));
            st->btn_tw_rdef  = add0(CreateWindowExW(0, L"BUTTON", L"Reset All to Windows Defaults",
                WS_CHILD | WS_VISIBLE, 370, 356, 205, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_RESET_DEF), st->hInst, nullptr));

            HWND lbl_t0_tip = add0(CreateWindowExW(0, L"STATIC",
                L"Tip: Most Explorer tweaks take effect immediately after clicking 'Restart Explorer'.\r\n"
                L"You can also export all tweaks + Win11 fixes + I/O tweaks + routes into a portable .w32b profile from the Hub.",
                WS_CHILD | WS_VISIBLE, 28, 408, 750, 42, hwnd, nullptr, st->hInst, nullptr));
            st->tab0_adv_ctrls = {st->chk_lock, st->chk_sec, st->chk_shake, lbl_t0_tip};

            add_tooltip(tip, hwnd, st->chk_ctx,    L"Registers the standard HKCU CLSID override so right-click opens the full classic menu directly on Windows 11.");
            add_tooltip(tip, hwnd, st->chk_ext,    L"Prevents disguised files like 'invoice.pdf.exe' by always showing real file extensions.");
            add_tooltip(tip, hwnd, st->chk_hid,    L"Shows hidden folders like AppData and ProgramData in File Explorer.");
            add_tooltip(tip, hwnd, st->chk_lock,   L"Sets NoLockScreen=1 so you don't have to swipe/click away the lock screen before typing your password.");
            add_tooltip(tip, hwnd, st->chk_recall, L"Sets DisableAIDataAnalysis=1 policy to turn off Windows 11 Recall background screenshots.");
            add_tooltip(tip, hwnd, st->chk_bing,   L"Stops Start Menu search from sending local search queries to Bing web search.");
            add_tooltip(tip, hwnd, st->chk_sec,    L"Displays HH:MM:SS on the taskbar clock.");
            add_tooltip(tip, hwnd, st->chk_shake,  L"Stops shaking a window title bar from minimizing all your other open windows.");
            add_tooltip(tip, hwnd, st->btn_tw_apply, L"Write all checked/unchecked Explorer tweaks to the Windows registry.");
            add_tooltip(tip, hwnd, st->btn_tw_rexp,  L"Safely restarts explorer.exe so taskbar and context menu changes appear immediately.");
            add_tooltip(tip, hwnd, st->btn_tw_rdef,  L"Removes all Win32Bridge Explorer tweak overrides and restores stock Windows defaults.");

            // ---------------- TAB 1: Win11 Annoyances & Fixes ----------------
            auto add1 = [&](HWND h) { st->tab1_ctrls.push_back(h); return h; };
            HWND t1_fix_hdr = add1(CreateWindowExW(0, L"STATIC",
                L"Disable common Windows 11 annoyances (ucpd.sys, 24H2 network sharing, Open File warning) — 100% reversible:",
                WS_CHILD | WS_VISIBLE, 28, 48, 764, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_ucpd = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable ucpd.sys (User Choice Protection Driver && 'UCPD velocity' task — unlocks default apps; Admin + reboot)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 80, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_UCPD), st->hInst, nullptr));
            st->chk_smb = add1(CreateWindowExW(0, L"BUTTON",
                L"Fix Win11 24H2 Network Sharing / NAS / SMB Issues (Guest access, SMB signing, Mapped drives && Discovery — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 112, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_SMB_SHARING), st->hInst, nullptr));
            st->chk_openwarn = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable 'Open File - Security Warning' Popups (downloaded .exe/.zip && LAN/UNC shares — Mark of the Web)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 144, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_OPEN_WARN), st->hInst, nullptr));
            st->chk_ads = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable Windows 11 Ads, Tips, Suggested Apps && 'Finish setting up your device' Nag Screen",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 176, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_ADS_TIPS), st->hInst, nullptr));
            st->chk_telem = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable Windows Telemetry, Advertising ID && Tailored Diagnostic Experiences",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 208, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_TELEMETRY), st->hInst, nullptr));
            st->chk_smart = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable SmartScreen 'Windows protected your PC' App Warning (Advanced — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 240, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_SMARTSCREEN), st->hInst, nullptr));
            st->chk_wudrv = add1(CreateWindowExW(0, L"BUTTON",
                L"Stop Windows Update from Auto-Overwriting Hardware Drivers (GPU / Wi-Fi / Audio — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 272, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_WU_DRIVERS), st->hInst, nullptr));
            st->chk_fastboot = add1(CreateWindowExW(0, L"BUTTON",
                L"Disable Windows Fast Startup / Hibernation Lock (fixes dual-boot && sleep/wake bugs — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 304, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_FIX_FAST_START), st->hInst, nullptr));

            st->btn_fix_apply = add1(CreateWindowExW(0, L"BUTTON", L"Apply Selected Fixes",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 352, 188, 34, hwnd, reinterpret_cast<HMENU>(ID_FIX_APPLY), st->hInst, nullptr));
            st->btn_fix_reverse = add1(CreateWindowExW(0, L"BUTTON", L"Reverse All (Restore Win11 Defaults)",
                WS_CHILD | WS_VISIBLE, 228, 352, 232, 34, hwnd, reinterpret_cast<HMENU>(ID_FIX_REVERSE_ALL), st->hInst, nullptr));
            if (!st->is_admin) {
                st->btn_fix_admin = add1(CreateWindowExW(0, L"BUTTON", L"Restart as Admin (UAC)",
                    WS_CHILD | WS_VISIBLE, 472, 352, 178, 34, hwnd, reinterpret_cast<HMENU>(ID_FIX_ADMIN_UAC), st->hInst, nullptr));
                add_tooltip(tip, hwnd, st->btn_fix_admin,
                    L"Relaunches this window with Administrator rights so ucpd.sys, SMB Network Sharing, and HKLM policies can be changed or reversed.");
            }

            HWND lbl_t1_fix_tip = add1(CreateWindowExW(0, L"STATIC",
                L"Note: Disabling/re-enabling ucpd.sys requires a Windows restart to unload/reload the kernel filter driver.\r\n"
                L"Click 'Reverse All (Restore Win11 Defaults)' anytime to undo every fix and restore stock Windows 11 settings.",
                WS_CHILD | WS_VISIBLE, 28, 404, 754, 44, hwnd, nullptr, st->hInst, nullptr));
            st->tab1_adv_ctrls = {st->chk_smart, st->chk_wudrv, st->chk_fastboot, lbl_t1_fix_tip};

            add_tooltip(tip, hwnd, st->chk_ucpd,
                L"Sets HKLM\\SYSTEM\\CurrentControlSet\\Services\\UCPD Start=4 and disables the '\\Microsoft\\Windows\\AppxDeploymentClient\\UCPD velocity' scheduled task so Windows stops blocking default browser/PDF changes. Uncheck & Apply (or click Reverse All) to restore Start=1 and re-enable the task.");
            add_tooltip(tip, hwnd, st->chk_smb,
                L"Fixes Windows 11 24H2 broken NAS/Samba/LAN shares by setting AllowInsecureGuestAuth=1, RequireSecuritySignature=0, EnableLinkedConnections=1, and starting FDResPub/fdPHost network discovery services.");
            add_tooltip(tip, hwnd, st->chk_openwarn,
                L"Stops 'Open File - Security Warning' prompts on downloaded executables/archives and LAN shares via SaveZoneInformation=1, LowRiskFileTypes, and Local Intranet Zone 1806=0 (current user, instant, 100% reversible).");
            add_tooltip(tip, hwnd, st->chk_ads,
                L"Turns off Windows 11 ContentDeliveryManager suggestions, silent app installs, and the 'Let's finish setting up your device' SCOOBE screen.");
            add_tooltip(tip, hwnd, st->chk_telem,
                L"Sets AllowTelemetry=0 policy and disables Advertising ID and Tailored Experiences.");
            add_tooltip(tip, hwnd, st->chk_smart,
                L"Turns off the SmartScreen popup for unsigned Win32 apps (reversible back to Warn anytime).");
            add_tooltip(tip, hwnd, st->chk_wudrv,
                L"Sets ExcludeWUDriversInQualityUpdate=1 so Windows Update won't silently overwrite your GPU/Wi-Fi/chipset drivers.");
            add_tooltip(tip, hwnd, st->chk_fastboot,
                L"Sets HiberbootEnabled=0 so Shutdown performs a true clean shutdown (fixes dual-boot NTFS locks and hardware wake glitches).");
            add_tooltip(tip, hwnd, st->btn_fix_apply,
                L"Applies every checked fix and reverses any unchecked fix cleanly.");
            add_tooltip(tip, hwnd, st->btn_fix_reverse,
                L"1-Click Undo: re-enables ucpd.sys + UCPD velocity task, restores stock 24H2 SMB defaults, restores Open File Security Warning, and removes all Win11 fix overrides.");

            // ---------------- TAB 2: Disk & Network I/O Tweaks ----------------
            auto add2 = [&](HWND h) { st->tab2_ctrls.push_back(h); return h; };
            HWND t2_io_hdr = add2(CreateWindowExW(0, L"STATIC",
                L"Reversible Disk, NTFS && Network I/O performance tweaks (reduces background writes && latency — Admin):",
                WS_CHILD | WS_VISIBLE, 28, 48, 764, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_io_lastacc = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable NTFS Last Access Timestamp Updates (cuts extra SSD/HDD metadata writes on every read)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 80, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_LAST_ACCESS), st->hInst, nullptr));
            st->chk_io_8dot3 = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable Legacy 8.3 DOS Short Filenames (faster large folders, builds && installs — NtfsDisable8dot3NameCreation)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 112, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_8DOT3), st->hInst, nullptr));
            st->chk_io_ntfsmem = add2(CreateWindowExW(0, L"BUTTON",
                L"Increase NTFS Metadata Cache (NtfsMemoryUsage=2 — speeds up file browsing && searches on 4 GB+ RAM PCs)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 144, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_NTFS_MEM), st->hInst, nullptr));
            st->chk_io_longpath = add2(CreateWindowExW(0, L"BUTTON",
                L"Enable Win32 Long File Paths >260 Chars (LongPathsEnabled=1 — prevents deep-folder copy/extract I/O errors)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 176, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_LONG_PATHS), st->hInst, nullptr));
            st->chk_io_wsearch = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable Windows Search Indexer (WSearch — stops constant background disk thrashing; instant)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 208, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_WSEARCH), st->hInst, nullptr));
            st->chk_io_sysmain = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable SysMain / Superfetch Service (Advanced — stops background prefetch disk I/O spikes; instant)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 240, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_SYSMAIN), st->hInst, nullptr));
            st->chk_io_netthrot = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable MMCSS Network Throttling Index (Advanced — removes 10-packet/ms multimedia LAN/SMB cap)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 272, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_NET_THROTTLE), st->hInst, nullptr));
            st->chk_io_pageexec = add2(CreateWindowExW(0, L"BUTTON",
                L"Disable Paging Executive (Advanced — keeps Windows kernel && drivers in RAM instead of pagefile.sys; 8 GB+ RAM)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 304, 754, 24, hwnd, reinterpret_cast<HMENU>(ID_IO_PAGING_EXEC), st->hInst, nullptr));

            st->btn_io_apply = add2(CreateWindowExW(0, L"BUTTON", L"Apply I/O Tweaks",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 352, 188, 34, hwnd, reinterpret_cast<HMENU>(ID_IO_APPLY), st->hInst, nullptr));
            st->btn_io_reverse = add2(CreateWindowExW(0, L"BUTTON", L"Reverse All I/O (Restore Defaults)",
                WS_CHILD | WS_VISIBLE, 228, 352, 232, 34, hwnd, reinterpret_cast<HMENU>(ID_IO_REVERSE_ALL), st->hInst, nullptr));
            if (!st->is_admin) {
                st->btn_io_admin = add2(CreateWindowExW(0, L"BUTTON", L"Restart as Admin (UAC)",
                    WS_CHILD | WS_VISIBLE, 472, 352, 178, 34, hwnd, reinterpret_cast<HMENU>(ID_IO_ADMIN_UAC), st->hInst, nullptr));
                add_tooltip(tip, hwnd, st->btn_io_admin,
                    L"Relaunches this window with Administrator rights so NTFS FileSystem keys, WSearch/SysMain services, and MMCSS network settings can be applied or reversed.");
            }

            HWND lbl_t2_io_tip = add2(CreateWindowExW(0, L"STATIC",
                L"Note: WSearch && SysMain stop/start immediately. NTFS && Memory Management flags take full effect after a Windows restart.\r\n"
                L"Click 'Reverse All I/O (Restore Defaults)' anytime to restore stock Windows NTFS, Search, SysMain && Network I/O defaults.",
                WS_CHILD | WS_VISIBLE, 28, 404, 754, 44, hwnd, nullptr, st->hInst, nullptr));
            st->tab2_adv_ctrls = {st->chk_io_sysmain, st->chk_io_netthrot, st->chk_io_pageexec, lbl_t2_io_tip};

            add_tooltip(tip, hwnd, st->chk_io_lastacc,
                L"Sets NtfsDisableLastAccessUpdate=0x80000001 so Windows stops writing a new timestamp to disk every time a file or folder is opened/read. Reverses to 0x80000002 (System Managed).");
            add_tooltip(tip, hwnd, st->chk_io_8dot3,
                L"Sets NtfsDisable8dot3NameCreation=1 so NTFS skips generating legacy 16-bit DOS short names (PROGRA~1) for every new file. Reverses to 2 (Per-volume default).");
            add_tooltip(tip, hwnd, st->chk_io_ntfsmem,
                L"Sets NtfsMemoryUsage=2 to enlarge the NTFS paged pool metadata cache for faster directory enumeration and file I/O. Reverses to 1 (Default).");
            add_tooltip(tip, hwnd, st->chk_io_longpath,
                L"Sets LongPathsEnabled=1 so modern Win32 apps can read/write paths longer than 260 characters without failing. Reverses to 0.");
            add_tooltip(tip, hwnd, st->chk_io_wsearch,
                L"Stops and disables the Windows Search (WSearch) background indexer service to eliminate 100% disk spikes on HDDs and older SSDs. Reverses back to Auto-Start & starts immediately.");
            add_tooltip(tip, hwnd, st->chk_io_sysmain,
                L"Stops and disables SysMain (Superfetch) background preloading service — helpful on SSDs or when background disk I/O stutters apps/games. Reverses back to Auto-Start.");
            add_tooltip(tip, hwnd, st->chk_io_netthrot,
                L"Sets MMCSS NetworkThrottlingIndex=0xFFFFFFFF to lift Windows' 10-packet/ms background network throttle during audio/video playback for higher LAN/SMB throughput. Reverses to 10.");
            add_tooltip(tip, hwnd, st->chk_io_pageexec,
                L"Sets DisablePagingExecutive=1 so Windows keeps kernel-mode code and drivers resident in physical RAM instead of paging them out to disk. Recommended for 8 GB+ RAM; reverses to 0.");
            add_tooltip(tip, hwnd, st->btn_io_apply,
                L"Applies every checked Disk, NTFS & Network I/O tweak and restores any unchecked tweak to stock Windows defaults.");
            add_tooltip(tip, hwnd, st->btn_io_reverse,
                L"1-Click Undo: restores stock NTFS flags, re-enables WSearch & SysMain services, restores NetworkThrottlingIndex=10, and restores DisablePagingExecutive=0.");

            // ---------------- TAB 3: Multi-Shell Companion Bridge ----------------
            auto add3 = [&](HWND h) { st->tab3_ctrls.push_back(h); return h; };
            HWND t3_hdr = add3(CreateWindowExW(0, L"STATIC",
                L"Works with ANY Shell: Open-Shell, ExplorerPatcher, StartAllBack, Start11, RetroBar, Windhawk, Cairo, Blackbox, LiteStep, or Custom .exe",
                WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP, 28, 46, 764, 20, hwnd, nullptr, st->hInst, nullptr));

            st->lbl_active_shell = add3(CreateWindowExW(0, L"STATIC", L"Scanning shells...",
                WS_CHILD | WS_VISIBLE, 28, 68, 764, 20, hwnd, reinterpret_cast<HMENU>(ID_SH_LBL_ACTIVE), st->hInst, nullptr));

            st->lv_shells = add3(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 92, 764, 240, hwnd, reinterpret_cast<HMENU>(ID_SH_LIST), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_shells, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_shells, 0, L"Shell / Companion", 155);
            lv_add_column(st->lv_shells, 1, L"Category", 145);
            lv_add_column(st->lv_shells, 2, L"Status", 135);
            lv_add_column(st->lv_shells, 3, L"Executable Path", 308);

            // Custom shell registration bar (Advanced)
            HWND lbl_cust = add3(CreateWindowExW(0, L"STATIC", L"Custom Shell .exe:", WS_CHILD | WS_VISIBLE,
                28, 344, 118, 22, hwnd, nullptr, st->hInst, nullptr));
            st->edit_custom = add3(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", utf8_to_wide(st->cfg.custom_shell_path).c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 148, 340, 444, 24,
                hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_EDIT), st->hInst, nullptr));
            HWND b_brw  = add3(CreateWindowExW(0, L"BUTTON", L"Browse .exe...", WS_CHILD | WS_VISIBLE,
                598, 339, 96, 26, hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_BROWSE), st->hInst, nullptr));
            HWND b_csav = add3(CreateWindowExW(0, L"BUTTON", L"Save Custom",   WS_CHILD | WS_VISIBLE,
                700, 339, 92, 26, hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_SAVE), st->hInst, nullptr));

            // Row 1 shell actions
            HWND b_pref       = add3(CreateWindowExW(0, L"BUTTON", L"Set Preferred Shell",     WS_CHILD | WS_VISIBLE, 28, 378, 148, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_SET_PREF), st->hInst, nullptr));
            st->btn_sh_launch = add3(CreateWindowExW(0, L"BUTTON", L"Launch Shell / Config",   WS_CHILD | WS_VISIBLE, 184, 378, 152, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_LAUNCH), st->hInst, nullptr));
            HWND b_login      = add3(CreateWindowExW(0, L"BUTTON", L"Set as HKCU Login Shell", WS_CHILD | WS_VISIBLE, 344, 378, 166, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_SET_LOGIN), st->hInst, nullptr));
            HWND b_rlog       = add3(CreateWindowExW(0, L"BUTTON", L"Reset Login to explorer", WS_CHILD | WS_VISIBLE, 518, 378, 158, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_RESET_LOGIN), st->hInst, nullptr));
            st->btn_sh_ref    = add3(CreateWindowExW(0, L"BUTTON", L"Rescan",                  WS_CHILD | WS_VISIBLE, 684, 378, 108, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_REFRESH), st->hInst, nullptr));

            // Row 2 shell actions
            HWND b_cprof      = add3(CreateWindowExW(0, L"BUTTON", L"Classic Desktop Profile (Safe Start/UWP Guard)...",
                WS_CHILD | WS_VISIBLE, 28, 418, 340, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_CLASSIC_PROF), st->hInst, nullptr));
            st->btn_sh_web    = add3(CreateWindowExW(0, L"BUTTON", L"Open Selected Shell Website",
                WS_CHILD | WS_VISIBLE, 378, 418, 200, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_WEBSITE), st->hInst, nullptr));

            HWND lbl_t3_note  = add3(CreateWindowExW(0, L"STATIC",
                L"Note: Full Shell replacements (Cairo, bbLean, LiteStep, or Custom .exe) can replace explorer.exe per-user via HKCU Winlogon\\Shell without touching other users.",
                WS_CHILD | WS_VISIBLE, 28, 456, 764, 24, hwnd, nullptr, st->hInst, nullptr));
            st->tab3_adv_ctrls = {lbl_cust, st->edit_custom, b_brw, b_csav, b_pref, b_login, b_rlog, b_cprof, lbl_t3_note};

            add_tooltip(tip, hwnd, st->edit_custom, L"Enter or browse to ANY custom Windows shell executable (.exe) you want Win32Bridge to partner with.");
            add_tooltip(tip, hwnd, b_brw,   L"Pick any shell executable (.exe) from your hard drive.");
            add_tooltip(tip, hwnd, b_csav,  L"Save your custom shell path into win32bridge.ini and set it as preferred.");
            add_tooltip(tip, hwnd, b_pref,  L"Mark the selected shell in the list as your preferred companion shell for Win32Bridge.");
            add_tooltip(tip, hwnd, st->btn_sh_launch, L"Start the selected shell or open its configuration window.");
            add_tooltip(tip, hwnd, b_login, L"Sets HKCU\\...\\Winlogon\\Shell to the selected full shell executable for your Windows user account.");
            add_tooltip(tip, hwnd, b_rlog,  L"1-click safety restore: removes the custom HKCU Login Shell override so standard explorer.exe runs at sign-in.");
            add_tooltip(tip, hwnd, st->btn_sh_ref, L"Re-scan installed and running alternative Windows shells.");
            add_tooltip(tip, hwnd, b_cprof, L"Verifies an alternative shell is installed before opening UWP Manager to safely disable StartMenuExperienceHost & ShellExperienceHost.");
            add_tooltip(tip, hwnd, st->btn_sh_web, L"Open the official download/project page for the selected shell in your default browser.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 506, 646, 22, hwnd, reinterpret_cast<HMENU>(ID_TS_STATUS), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>",
                WS_CHILD | WS_VISIBLE, 668, 502, 140, 26, hwnd, reinterpret_cast<HMENU>(ID_TS_MODE_TOGGLE), st->hInst, nullptr);
            add_tooltip(tip, hwnd, st->btn_mode, L"Toggle between Beginner Simple View and Advanced Options (extra tweaks, SmartScreen/WU/FastStart, SysMain/NetworkThrottle/PagingExec I/O, Custom .exe shell & HKCU Login Shell).");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(t0_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t1_fix_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t2_io_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t3_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(st->lbl_active_shell, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            st->simple_mode = st->cfg.simple_mode;
            apply_window_theme(hwnd, st->cfg.theme_mode);
            sync_tweaks_ui(st);
            refresh_shells(st);

            TabCtrl_SetCurSel(st->tab, st->init_tab);
            return 0;
        }

        case WM_TS_APPLY_MODE:
            apply_ts_view_mode(st, hwnd);
            return 0;

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_TS_TAB && nm->code == TCN_SELCHANGE) {
                apply_ts_view_mode(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            switch (id) {
                case ID_TS_MODE_TOGGLE:
                    st->simple_mode = !st->simple_mode;
                    apply_ts_view_mode(st, hwnd);
                    break;
                case ID_TW_APPLY: {
                    create_auto_safety_snapshot("Before-Explorer-Tweaks");
                    ShellTweakState tw;
                    tw.classic_context_menu      = (SendMessageW(st->chk_ctx,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_file_extensions      = (SendMessageW(st->chk_ext,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_hidden_files         = (SendMessageW(st->chk_hid,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_lock_screen       = (SendMessageW(st->chk_lock,   BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_recall_ai         = (SendMessageW(st->chk_recall, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_bing_start_search = (SendMessageW(st->chk_bing,   BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_clock_seconds        = (SendMessageW(st->chk_sec,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_aero_shake        = (SendMessageW(st->chk_shake,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    apply_explorer_tweaks_only(tw);
                    SetWindowTextW(st->lbl_status, L"Applied Explorer tweaks (auto-snapshot saved). Click 'Restart Explorer' for Context Menu or Clock.");
                    break;
                }
                case ID_TW_RESTART_EXP:
                    restart_explorer_shell();
                    SetWindowTextW(st->lbl_status, L"Restarted explorer.exe cleanly.");
                    break;
                case ID_TW_RESET_DEF: {
                    ShellTweakState def;
                    def.show_file_extensions = false;
                    apply_explorer_tweaks_only(def);
                    sync_tweaks_ui(st);
                    SetWindowTextW(st->lbl_status, L"Reset Explorer tweaks to stock Windows defaults.");
                    break;
                }
                case ID_FIX_APPLY: {
                    create_auto_safety_snapshot("Before-Win11-Fixes");
                    ShellTweakState tw;
                    tw.disable_ucpd_driver       = (SendMessageW(st->chk_ucpd,     BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.fix_win11_smb_sharing     = (SendMessageW(st->chk_smb,      BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_open_file_warning = (SendMessageW(st->chk_openwarn, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_win11_ads_tips    = (SendMessageW(st->chk_ads,      BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_telemetry_nags    = (SendMessageW(st->chk_telem,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_smartscreen_nag   = (SendMessageW(st->chk_smart,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_wu_driver_updates = (SendMessageW(st->chk_wudrv,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_fast_startup      = (SendMessageW(st->chk_fastboot, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    bool reboot = false, need_adm = false;
                    apply_win11_annoyances_only(tw, &reboot, &need_adm);
                    sync_tweaks_ui(st);
                    if (need_adm && !st->is_admin) {
                        SetWindowTextW(st->lbl_status, L"Applied HKCU fixes (Open File Warning / Ads). Click 'Restart as Admin (UAC)' for ucpd.sys & SMB fixes.");
                    } else if (reboot) {
                        SetWindowTextW(st->lbl_status, L"Applied Win11 fixes (auto-snapshot saved)! Restart Windows once so ucpd.sys unloads cleanly.");
                    } else {
                        SetWindowTextW(st->lbl_status, L"Applied selected Windows 11 fixes cleanly (auto-snapshot saved, 100% reversible).");
                    }
                    break;
                }
                case ID_FIX_REVERSE_ALL: {
                    ShellTweakState def; // all 8 Win11 annoyance flags default to false
                    bool reboot = false, need_adm = false;
                    apply_win11_annoyances_only(def, &reboot, &need_adm);
                    sync_tweaks_ui(st);
                    SetWindowTextW(st->lbl_status,
                        (need_adm && !st->is_admin)
                            ? L"Reversed user fixes. Click 'Restart as Admin (UAC)' to also reverse ucpd.sys & SMB settings."
                            : L"Reversed all Windows 11 annoyance fixes back to stock Windows defaults.");
                    break;
                }
                case ID_FIX_ADMIN_UAC:
                    ShellExecuteW(hwnd, L"runas", get_exe_path().c_str(), L"--applet fixes", nullptr, SW_SHOWNORMAL);
                    DestroyWindow(hwnd);
                    break;
                case ID_IO_APPLY: {
                    create_auto_safety_snapshot("Before-IO-Tweaks");
                    ShellTweakState tw;
                    tw.io_disable_last_access  = (SendMessageW(st->chk_io_lastacc,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_disable_8dot3        = (SendMessageW(st->chk_io_8dot3,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_ntfs_mem_usage       = (SendMessageW(st->chk_io_ntfsmem,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_long_paths           = (SendMessageW(st->chk_io_longpath, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_disable_wsearch      = (SendMessageW(st->chk_io_wsearch,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_disable_sysmain      = (SendMessageW(st->chk_io_sysmain,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_disable_net_throttle = (SendMessageW(st->chk_io_netthrot, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.io_disable_paging_exec  = (SendMessageW(st->chk_io_pageexec, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    bool reboot = false, need_adm = false;
                    apply_io_tweaks_only(tw, &reboot, &need_adm);
                    sync_tweaks_ui(st);
                    if (need_adm && !st->is_admin) {
                        SetWindowTextW(st->lbl_status, L"Disk & Network I/O tweaks modify HKLM/services — click 'Restart as Admin (UAC)' to apply them.");
                    } else if (reboot) {
                        SetWindowTextW(st->lbl_status, L"Applied Disk & Network I/O tweaks! Restart Windows once for NTFS/Memory flags to take full effect.");
                    } else {
                        SetWindowTextW(st->lbl_status, L"Applied selected Disk & Network I/O tweaks cleanly (100% reversible).");
                    }
                    break;
                }
                case ID_IO_REVERSE_ALL: {
                    ShellTweakState def; // all 8 io_* flags default to false
                    bool reboot = false, need_adm = false;
                    apply_io_tweaks_only(def, &reboot, &need_adm);
                    sync_tweaks_ui(st);
                    SetWindowTextW(st->lbl_status,
                        (need_adm && !st->is_admin)
                            ? L"Administrator rights required to reverse NTFS/service I/O tweaks — click 'Restart as Admin (UAC)'."
                            : L"Reversed all Disk & Network I/O tweaks back to stock Windows defaults.");
                    break;
                }
                case ID_IO_ADMIN_UAC:
                    ShellExecuteW(hwnd, L"runas", get_exe_path().c_str(), L"--applet io", nullptr, SW_SHOWNORMAL);
                    DestroyWindow(hwnd);
                    break;
                case ID_SH_REFRESH:
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Re-scanned installed & running Windows shells.");
                    break;
                case ID_SH_CUSTOM_BROWSE: {
                    wchar_t file_buf[MAX_PATH] = {};
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file_buf;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                    if (GetOpenFileNameW(&ofn)) {
                        SetWindowTextW(st->edit_custom, file_buf);
                    }
                    break;
                }
                case ID_SH_CUSTOM_SAVE: {
                    wchar_t buf[MAX_PATH * 2] = {};
                    GetWindowTextW(st->edit_custom, buf, MAX_PATH * 2 - 1);
                    st->cfg.custom_shell_path = wide_to_utf8(buf);
                    if (!st->cfg.custom_shell_path.empty()) {
                        st->cfg.preferred_shell_id = "custom";
                    }
                    save_config_file(get_config_path_utf8(), st->cfg);
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Saved custom shell executable path to win32bridge.ini.");
                    break;
                }
                case ID_SH_SET_PREF: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size()) {
                        st->cfg.preferred_shell_id = st->shells[static_cast<size_t>(sel)].id;
                        save_config_file(get_config_path_utf8(), st->cfg);
                        refresh_shells(st);
                        SetWindowTextW(st->lbl_status,
                            (L"Set preferred companion shell to: " + st->shells[static_cast<size_t>(sel)].name).c_str());
                    }
                    break;
                }
                case ID_SH_LAUNCH: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size()) {
                        const auto& sh = st->shells[static_cast<size_t>(sel)];
                        if (sh.exe_path.empty()) {
                            SetWindowTextW(st->lbl_status, L"Selected shell is not installed on disk. Click 'Open Selected Shell Website' or browse a custom .exe.");
                        } else {
                            std::wstring cmd = L"\"" + sh.exe_path + L"\"";
                            if (!sh.config_args.empty()) cmd += L" " + sh.config_args;
                            launch_shell_command(cmd);
                            SetWindowTextW(st->lbl_status, (L"Launched: " + cmd).c_str());
                        }
                    }
                    break;
                }
                case ID_SH_SET_LOGIN: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->shells.size()) break;
                    const auto& sh = st->shells[static_cast<size_t>(sel)];
                    if (!sh.installed || sh.exe_path.empty()) {
                        MessageBoxW(hwnd,
                            L"The selected shell executable was not found on this PC.\nInstall it first or pick an existing custom .exe before setting it as your Windows Login Shell.",
                            L"Shell Not Found", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    std::wstring prompt = L"Set HKCU\\...\\Winlogon\\Shell to:\n\n" + sh.exe_path +
                                          L"\n\nThis replaces explorer.exe at sign-in for YOUR user account only.\n"
                                          L"You can restore explorer.exe anytime with 1 click ('Reset Login to explorer').\n\nContinue?";
                    if (MessageBoxW(hwnd, prompt.c_str(), L"Confirm Custom HKCU Login Shell", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        if (write_sz(HKEY_CURRENT_USER, kWinlogonHkcu, L"Shell", sh.exe_path)) {
                            refresh_shells(st);
                            SetWindowTextW(st->lbl_status, (L"HKCU Login Shell set to: " + sh.exe_path).c_str());
                        }
                    }
                    break;
                }
                case ID_SH_RESET_LOGIN: {
                    HKEY hk = nullptr;
                    if (RegOpenKeyExW(HKEY_CURRENT_USER, kWinlogonHkcu, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
                        RegDeleteValueW(hk, L"Shell");
                        RegCloseKey(hk);
                    }
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Restored HKCU Login Shell back to stock Windows explorer.exe.");
                    break;
                }
                case ID_SH_CLASSIC_PROF: {
                    bool any_shell = false;
                    std::wstring found_name;
                    for (const auto& sh : st->shells) {
                        if (sh.installed) { any_shell = true; found_name = sh.name; break; }
                    }
                    if (!any_shell) {
                        MessageBoxW(hwnd,
                            L"Safety Guard: No alternative shell (Open-Shell, RetroBar, StartAllBack, Start11, ExplorerPatcher, Cairo, Blackbox, LiteStep, or Custom .exe) is detected yet.\n\n"
                            L"Install or configure ANY alternative shell first so you keep a Start Menu & Taskbar before disabling Windows' UWP StartMenuExperienceHost.",
                            L"Classic Desktop Profile — Shell Required", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    std::wstring msg = L"Detected alternative shell: " + found_name +
                                       L"\n\nSafe to disable UWP StartMenuExperienceHost & ShellExperienceHost! "
                                       L"Opening the UWP Component Manager now so you can disable or rename them with 1-click restore.";
                    MessageBoxW(hwnd, msg.c_str(), L"Classic Desktop Profile Ready", MB_OK | MB_ICONINFORMATION);
                    launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp");
                    break;
                }
                case ID_SH_WEBSITE: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size() && !st->shells[static_cast<size_t>(sel)].website.empty()) {
                        launch_default_browser(st->shells[static_cast<size_t>(sel)].website, utf8_to_wide(st->cfg.custom_browser));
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

ShellTweakState read_shell_tweaks_from_registry() {
    ShellTweakState tw;
    tw.classic_context_menu = reg_key_exists(HKEY_CURRENT_USER, kClsidWin11Ctx);

    DWORD v = 1;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"HideFileExt", v)) tw.show_file_extensions = (v == 0);
    v = 2;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"Hidden", v)) tw.show_hidden_files = (v == 1);
    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kPoliciesPers, L"NoLockScreen", v)) tw.disable_lock_screen = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kPoliciesAI, L"DisableAIDataAnalysis", v)) tw.disable_recall_ai = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kPoliciesExplorer, L"DisableSearchBoxSuggestions", v)) tw.disable_bing_start_search = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"ShowSecondsInSystemClock", v)) tw.show_clock_seconds = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"DisallowShaking", v)) tw.disable_aero_shake = (v == 1);

    // Read Win11 Annoyance Fix states
    v = 1;
    if (read_dword(HKEY_LOCAL_MACHINE, kUcpdServiceKey, L"Start", v)) tw.disable_ucpd_driver = (v == 4);
    DWORD guest = 0, sig = 1;
    bool has_guest = read_dword(HKEY_LOCAL_MACHINE, kLanmanParams, L"AllowInsecureGuestAuth", guest);
    bool has_sig   = read_dword(HKEY_LOCAL_MACHINE, kLanmanParams, L"RequireSecuritySignature", sig);
    tw.fix_win11_smb_sharing = (has_guest && guest == 1) || (has_sig && sig == 0);

    DWORD sz_info = 0;
    bool has_sz = read_dword(HKEY_CURRENT_USER, kPoliciesAttach, L"SaveZoneInformation", sz_info);
    std::wstring lrf = read_sz(HKEY_CURRENT_USER, kPoliciesAssoc, L"LowRiskFileTypes");
    tw.disable_open_file_warning = (has_sz && sz_info == 1) || !lrf.empty();

    v = 1;
    if (read_dword(HKEY_CURRENT_USER, kContentDelivery, L"SilentInstalledAppsEnabled", v)) tw.disable_win11_ads_tips = (v == 0);
    v = 1;
    if (read_dword(HKEY_LOCAL_MACHINE, kDataCollection, L"AllowTelemetry", v)) {
        tw.disable_telemetry_nags = (v == 0);
    } else if (read_dword(HKEY_CURRENT_USER, kAdvertisingInfo, L"Enabled", v)) {
        tw.disable_telemetry_nags = (v == 0);
    }

    std::wstring ss = read_sz(HKEY_LOCAL_MACHINE, kExplorerHklm, L"SmartScreenEnabled");
    DWORD ss_pol = 1;
    bool has_ss_pol = read_dword(HKEY_LOCAL_MACHINE, kSystemPolicyHklm, L"EnableSmartScreen", ss_pol);
    tw.disable_smartscreen_nag = (_wcsicmp(ss.c_str(), L"Off") == 0) || (has_ss_pol && ss_pol == 0);

    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kWuPolicyHklm, L"ExcludeWUDriversInQualityUpdate", v)) tw.disable_wu_driver_updates = (v == 1);
    v = 1;
    if (read_dword(HKEY_LOCAL_MACHINE, kSessionPowerKey, L"HiberbootEnabled", v)) tw.disable_fast_startup = (v == 0);

    // Read Disk, NTFS & Network I/O Tweak states
    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisableLastAccessUpdate", v))
        tw.io_disable_last_access = ((v & 1UL) == 1UL);
    v = 2;
    if (read_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsDisable8dot3NameCreation", v))
        tw.io_disable_8dot3 = (v == 1);
    v = 1;
    if (read_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"NtfsMemoryUsage", v))
        tw.io_ntfs_mem_usage = (v == 2);
    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kFileSystemKey, L"LongPathsEnabled", v))
        tw.io_long_paths = (v == 1);
    tw.io_disable_wsearch = is_service_disabled(L"WSearch");
    tw.io_disable_sysmain = is_service_disabled(L"SysMain");
    v = 10;
    if (read_dword(HKEY_LOCAL_MACHINE, kMmcssProfileKey, L"NetworkThrottlingIndex", v))
        tw.io_disable_net_throttle = (v == 0xFFFFFFFFUL);
    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kMemoryMgmtKey, L"DisablePagingExecutive", v))
        tw.io_disable_paging_exec = (v == 1);

    read_perf_tweaks_from_registry(tw);
    read_update_policy_from_registry(tw);
    read_context_verbs_from_registry(tw);

    return tw;
}

void apply_shell_tweaks_to_registry(const ShellTweakState& tw) {
    apply_explorer_tweaks_only(tw);
    apply_win11_annoyances_only(tw, nullptr, nullptr);
    apply_io_tweaks_only(tw, nullptr, nullptr);
    apply_perf_tweaks_to_registry(tw, nullptr, nullptr);
    apply_update_policy_to_registry(tw, nullptr);
    apply_context_verbs_to_registry(tw, nullptr);
}

int run_applet_tweaks_shells(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ts_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_TweaksShellsApplet";
    RegisterClassExW(&wc);

    TsState st;
    st.hInst = hInst;
    st.init_tab = (initial_tab >= 0 && initial_tab <= 3) ? initial_tab : 0;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Classic Tweaks, Win11 Fixes, I/O & Multi-Shell",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 836, 574, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Classic Tweaks, Win11 Fixes, I/O & Multi-Shell",
        L"Fix ucpd.sys, 24H2 SMB, Open File warnings, Disk/Network I/O tweaks & partner with any shell",
        false);
    SendMessageW(hwnd, WM_TS_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
