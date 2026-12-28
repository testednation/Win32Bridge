#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/uwp_manager.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum UwpCtrl {
    ID_UWP_ADMIN_BTN = 9101,
    ID_UWP_PRESET_BLOAT = 9102,
    ID_UWP_PRESET_BRIDGE = 9103,
    ID_UWP_PRESET_ALL = 9104,
    ID_UWP_UNCHECK_ALL = 9105,
    ID_UWP_LV = 9106,
    ID_UWP_ACT_DISABLE = 9110,
    ID_UWP_ACT_RENAME = 9111,
    ID_UWP_ACT_REMOVE = 9112,
    ID_UWP_ACT_RESTORE = 9113,
    ID_UWP_REFRESH = 9114,
    ID_UWP_LOG = 9115,
    ID_UWP_STATUS = 9116,
    ID_UWP_MODE_TOGGLE = 9117,
    ID_UWP_ACT_REMOVE_ALL = 9118,
};

constexpr UINT WM_UWP_WORK_DONE = WM_APP + 81;
constexpr UINT WM_UWP_APPLY_MODE = WM_APP + 82;

enum class UwpOp {
    Disable,
    Rename,
    Remove,
    RemoveAllUwp,
    RestoreAll
};

struct UwpState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND lbl_top = nullptr;
    HWND lv = nullptr;
    HWND log_box = nullptr;
    HWND lbl_status = nullptr;
    HWND btn_disable = nullptr;
    HWND btn_rename = nullptr;
    HWND btn_remove = nullptr;
    HWND btn_remove_all = nullptr;
    HWND btn_restore = nullptr;
    HWND btn_refresh = nullptr;
    HWND btn_mode = nullptr;
    std::vector<HWND> adv_ctrls;
    bool simple_mode = true;
    bool is_admin = false;
    bool busy = false;
    bool keep_store_on_remove_all = true;
    bool reregister_on_restore = false;

    UwpOp pending_op = UwpOp::Disable;
    std::vector<size_t> selected_indices;
    std::wstring worker_log;
};

static const wchar_t* kIfeoBase =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\";

std::wstring get_win_dir() {
    wchar_t buf[MAX_PATH] = L"C:\\Windows";
    GetWindowsDirectoryW(buf, MAX_PATH);
    return buf;
}

std::string get_undo_manifest_path() {
    return wide_to_utf8(get_appdata_dir() + L"\\uwp_undo.manifest");
}

std::vector<UwpUndoRecord> load_undo_manifest() {
    std::ifstream ifs(get_undo_manifest_path());
    if (!ifs.is_open()) return {};
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return parse_uwp_undo_records(ss.str());
}

void append_undo_record(const UwpUndoRecord& rec) {
    auto all = load_undo_manifest();
    for (const auto& r : all) {
        if (r.kind == rec.kind && r.target == rec.target) return; // already recorded
    }
    all.push_back(rec);
    std::ofstream ofs(get_undo_manifest_path(), std::ios::binary | std::ios::trunc);
    if (ofs.is_open()) {
        std::string txt = serialize_uwp_undo_records(all);
        ofs.write(txt.data(), static_cast<std::streamsize>(txt.size()));
    }
}

void save_undo_manifest(const std::vector<UwpUndoRecord>& recs) {
    std::ofstream ofs(get_undo_manifest_path(), std::ios::binary | std::ios::trunc);
    if (ofs.is_open()) {
        std::string txt = serialize_uwp_undo_records(recs);
        ofs.write(txt.data(), static_cast<std::streamsize>(txt.size()));
    }
}

bool is_ifeo_disabled(const std::string& exe_name) {
    if (exe_name.empty()) return false;
    HKEY hk = nullptr;
    std::wstring path = std::wstring(kIfeoBase) + utf8_to_wide(exe_name);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return false;
    wchar_t buf[256] = {};
    DWORD cb = sizeof(buf), type = 0;
    bool has_dbg = (RegQueryValueExW(hk, L"Debugger", nullptr, &type, reinterpret_cast<LPBYTE>(buf), &cb) == ERROR_SUCCESS &&
                    buf[0] != L'\0');
    RegCloseKey(hk);
    return has_dbg;
}

std::vector<std::wstring> find_matching_system_paths(const UwpComponent& c, bool find_disabled_suffix) {
    std::vector<std::wstring> out;
    std::wstring windir = get_win_dir();

    if (std::string(c.system_path) == "ImmersiveControlPanel" && c.exe_name[0] != '\0') {
        std::wstring base = windir + L"\\ImmersiveControlPanel\\" + utf8_to_wide(c.exe_name);
        std::wstring cand = find_disabled_suffix ? utf8_to_wide(make_disabled_rename_path(wide_to_utf8(base))) : base;
        if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) {
            out.push_back(cand);
        }
        return out;
    }

    if (std::string(c.system_path) == "SystemApps" && c.appx_pattern[0] != '\0') {
        std::wstring dir = windir + L"\\SystemApps\\";
        std::wstring pat = dir + utf8_to_wide(c.appx_pattern);
        if (find_disabled_suffix) pat += L".w32b_disabled";
        WIN32_FIND_DATAW fd = {};
        HANDLE hf = FindFirstFileW(pat.c_str(), &fd);
        if (hf != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') {
                    std::wstring name = fd.cFileName;
                    bool is_dis = (name.size() > 14 && name.compare(name.size() - 14, 14, L".w32b_disabled") == 0);
                    if (is_dis == find_disabled_suffix) {
                        out.push_back(dir + name);
                    }
                }
            } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
    }
    return out;
}

std::wstring query_service_status_str(const std::string& svc_name) {
    if (svc_name.empty()) return L"Active";
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return L"Service (Unknown)";
    std::wstring res = L"Not Found";
    SC_HANDLE svc = OpenServiceW(scm, utf8_to_wide(svc_name).c_str(), SERVICE_QUERY_CONFIG);
    if (svc) {
        DWORD needed = 0;
        QueryServiceConfigW(svc, nullptr, 0, &needed);
        if (needed > 0) {
            std::vector<BYTE> buf(needed);
            auto* cfg = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buf.data());
            if (QueryServiceConfigW(svc, cfg, needed, &needed)) {
                if (cfg->dwStartType == SERVICE_DISABLED) res = L"Disabled (Service)";
                else if (cfg->dwStartType == SERVICE_DEMAND_START) res = L"Manual (Active)";
                else res = L"Auto (Active)";
            }
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return res;
}

std::wstring detect_component_status(const UwpComponent& c) {
    if (c.kind == UwpKind::BackgroundSvc && c.service_name[0] != '\0') {
        return query_service_status_str(c.service_name);
    }
    if (!find_matching_system_paths(c, true).empty()) {
        return L"Renamed (.w32b_disabled)";
    }
    if (is_ifeo_disabled(c.exe_name)) {
        return L"Disabled (IFEO)";
    }
    if (c.kind == UwpKind::SystemAppHost) {
        if (find_matching_system_paths(c, false).empty()) return L"Not Present / Removed";
        return L"Active (SystemApp)";
    }
    return L"Active / Installed";
}

void set_ifeo_disable(const std::string& exe_name, std::wstring& log) {
    if (exe_name.empty()) return;
    std::wstring wexe = utf8_to_wide(exe_name);
    std::wstring key = std::wstring(kIfeoBase) + wexe;
    HKEY hk = nullptr;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, key.c_str(), 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr);
    if (rc != ERROR_SUCCESS) {
        log += L"[ERR] IFEO disable failed for " + wexe + L" (run as Administrator; err " + std::to_wstring(rc) + L")\r\n";
        return;
    }
    std::wstring stub = L"\"" + find_sibling_exe(L"msdispatch.exe") + L"\" --noop";
    DWORD cb = static_cast<DWORD>((stub.size() + 1) * sizeof(wchar_t));
    RegSetValueExW(hk, L"Debugger", 0, REG_SZ, reinterpret_cast<const BYTE*>(stub.c_str()), cb);
    const wchar_t* mark = L"1";
    RegSetValueExW(hk, L"Win32BridgeManaged", 0, REG_SZ, reinterpret_cast<const BYTE*>(mark), 4);
    RegCloseKey(hk);

    append_undo_record({"ifeo", exe_name, "1"});

    std::string cap;
    std::wstring tk = resolve_native_system_exe(L"taskkill.exe");
    run_hidden_command_capture(L"\"" + tk + L"\" /F /IM \"" + wexe + L"\"", cap, 5000);
    log += L"[OK] Disabled via IFEO stub: " + wexe + L"\r\n";
}

void disable_windows_service(const std::string& svc_name, std::wstring& log) {
    if (svc_name.empty()) return;
    std::wstring wsvc = utf8_to_wide(svc_name);
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        log += L"[ERR] Could not open Service Control Manager for " + wsvc + L" (run as Admin)\r\n";
        return;
    }
    SC_HANDLE svc = OpenServiceW(scm, wsvc.c_str(), SERVICE_QUERY_CONFIG | SERVICE_CHANGE_CONFIG | SERVICE_STOP);
    if (!svc) {
        log += L"[SKIP] Service not found or access denied: " + wsvc + L"\r\n";
        CloseServiceHandle(scm);
        return;
    }
    DWORD orig_start = SERVICE_DEMAND_START;
    DWORD needed = 0;
    QueryServiceConfigW(svc, nullptr, 0, &needed);
    if (needed > 0) {
        std::vector<BYTE> buf(needed);
        auto* cfg = reinterpret_cast<QUERY_SERVICE_CONFIGW*>(buf.data());
        if (QueryServiceConfigW(svc, cfg, needed, &needed)) {
            orig_start = cfg->dwStartType;
        }
    }
    if (orig_start != SERVICE_DISABLED) {
        append_undo_record({"service", svc_name, std::to_string(orig_start)});
    }
    SERVICE_STATUS ss = {};
    ControlService(svc, SERVICE_CONTROL_STOP, &ss);
    if (ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, SERVICE_DISABLED, SERVICE_NO_CHANGE,
                             nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
        log += L"[OK] Disabled service: " + wsvc + L" (previous start type " + std::to_wstring(orig_start) + L" saved)\r\n";
    } else {
        log += L"[ERR] ChangeServiceConfig failed for " + wsvc + L" (err " + std::to_wstring(GetLastError()) + L")\r\n";
    }
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
}

void set_uwp_policy_dword(HKEY root, const wchar_t* subkey, const wchar_t* val, DWORD dw) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) == ERROR_SUCCESS) {
        RegSetValueExW(hk, val, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&dw), sizeof(dw));
        RegCloseKey(hk);
    }
}

void delete_uwp_policy_value(HKEY root, const wchar_t* subkey, const wchar_t* val) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
        RegDeleteValueW(hk, val);
        RegCloseKey(hk);
    }
}

void delete_ifeo_key_native(const std::wstring& exe_w) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kIfeoBase, 0, native_reg_sam(KEY_WRITE | DELETE), &hk) == ERROR_SUCCESS) {
        reg_delete_tree_compat(hk, exe_w.c_str());
        RegCloseKey(hk);
    }
}

void rename_path_with_acl(const std::wstring& src, const std::wstring& dst, const std::string& exe_to_kill, std::wstring& log) {
    std::string cap;
    std::wstring tk = resolve_native_system_exe(L"taskkill.exe");
    if (!exe_to_kill.empty()) {
        run_hidden_command_capture(L"\"" + tk + L"\" /F /IM \"" + utf8_to_wide(exe_to_kill) + L"\"", cap, 5000);
    }
    if (MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_WRITE_THROUGH)) {
        log += L"[OK] Renamed: " + src + L" -> " + dst + L"\r\n";
        return;
    }
    // Take ownership & grant Administrators Full Control on SystemApps folder/file
    bool is_dir = (GetFileAttributesW(src.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
    std::wstring takeown_exe = resolve_native_system_exe(L"takeown.exe");
    std::wstring icacls_exe  = resolve_native_system_exe(L"icacls.exe");
    std::wstring takeown_cmd = is_dir
        ? (L"\"" + takeown_exe + L"\" /F \"" + src + L"\" /A /R /D Y")
        : (L"\"" + takeown_exe + L"\" /F \"" + src + L"\" /A");
    std::wstring icacls_cmd = is_dir
        ? (L"\"" + icacls_exe + L"\" \"" + src + L"\" /grant *S-1-5-32-544:F /T /C /Q")
        : (L"\"" + icacls_exe + L"\" \"" + src + L"\" /grant *S-1-5-32-544:F /C /Q");
    run_hidden_command_capture(takeown_cmd, cap, 20000);
    run_hidden_command_capture(icacls_cmd, cap, 20000);
    if (!exe_to_kill.empty()) {
        run_hidden_command_capture(L"\"" + tk + L"\" /F /IM \"" + utf8_to_wide(exe_to_kill) + L"\"", cap, 5000);
    }

    if (MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_WRITE_THROUGH)) {
        log += L"[OK] Renamed (after ACL grant): " + src + L" -> " + dst + L"\r\n";
    } else {
        log += L"[ERR] Rename failed for " + src + L" (err " + std::to_wstring(GetLastError()) +
               L" — file may be locked or require Administrator)\r\n";
    }
}

DWORD WINAPI uwp_worker_thread(LPVOID param) {
    auto* st = reinterpret_cast<UwpState*>(param);
    const auto& cat = uwp_catalog();
    std::wstring log;

    if (st->pending_op == UwpOp::Disable) {
        log += L"=== Disabling Selected UWP Components (Non-Destructive IFEO + Services + Policies) ===\r\n";
        for (size_t idx : st->selected_indices) {
            if (idx >= cat.size()) continue;
            const auto& c = cat[idx];
            if (c.exe_name[0] != '\0') set_ifeo_disable(c.exe_name, log);
            if (c.service_name[0] != '\0') disable_windows_service(c.service_name, log);
            if (std::string(c.id) == "widgets") {
                set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Dsh", L"AllowNewsAndInterests", 0);
                log += L"[OK] Applied Policy: AllowNewsAndInterests = 0 (Widgets disabled)\r\n";
            } else if (std::string(c.id) == "copilot") {
                set_uwp_policy_dword(HKEY_CURRENT_USER, L"Software\\Policies\\Microsoft\\Windows\\WindowsCopilot", L"TurnOffWindowsCopilot", 1);
                set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsCopilot", L"TurnOffWindowsCopilot", 1);
                log += L"[OK] Applied Policy: TurnOffWindowsCopilot = 1\r\n";
            } else if (std::string(c.id) == "content_delivery") {
                set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\CloudContent", L"DisableWindowsConsumerFeatures", 1);
                log += L"[OK] Applied Policy: DisableWindowsConsumerFeatures = 1\r\n";
            } else if (std::string(c.id) == "windows_store") {
                set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\WindowsStore", L"RemoveWindowsStore", 1);
                log += L"[OK] Applied Policy: RemoveWindowsStore = 1\r\n";
            }
        }
        log += L"Done. Click 'Restore All' anytime to undo every change.\r\n";
    } else if (st->pending_op == UwpOp::Rename) {
        log += L"=== Renaming Selected UWP SystemApps / Hosts to *.w32b_disabled ===\r\n";
        int count = 0;
        for (size_t idx : st->selected_indices) {
            if (idx >= cat.size()) continue;
            const auto& c = cat[idx];
            auto paths = find_matching_system_paths(c, false);
            for (const auto& p : paths) {
                std::string orig_u8 = wide_to_utf8(p);
                std::string dis_u8 = make_disabled_rename_path(orig_u8);
                std::wstring dst = utf8_to_wide(dis_u8);
                rename_path_with_acl(p, dst, c.exe_name, log);
                if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    append_undo_record({"rename", orig_u8, dis_u8});
                    ++count;
                }
            }
            if (paths.empty() && c.exe_name[0] != '\0') {
                // Store apps live in protected WindowsApps; fallback to IFEO stub for non-SystemApps
                set_ifeo_disable(c.exe_name, log);
            }
        }
        log += L"Renamed " + std::to_wstring(count) + L" SystemApps path(s). Use 'Restore All' to rename them back.\r\n";
    } else if (st->pending_op == UwpOp::Remove) {
        log += L"=== Removing Selected Appx & Provisioned Packages (AllUsers) ===\r\n";
        std::vector<std::string> patterns;
        for (size_t idx : st->selected_indices) {
            if (idx >= cat.size()) continue;
            const auto& c = cat[idx];
            if (c.appx_pattern[0] != '\0' && is_safe_appx_pattern(c.appx_pattern)) {
                patterns.push_back(c.appx_pattern);
            }
            if (c.service_name[0] != '\0') {
                disable_windows_service(c.service_name, log);
            }
        }
        if (patterns.empty()) {
            log += L"No Appx packages selected for removal.\r\n";
        } else {
            std::string script = build_appx_removal_ps_script(patterns);
            std::wstring tmp_ps = get_appdata_dir() + L"\\w32b_remove_uwp.ps1";
            {
                std::ofstream ofs(wide_to_utf8(tmp_ps), std::ios::binary | std::ios::trunc);
                ofs.write(script.data(), static_cast<std::streamsize>(script.size()));
            }
            std::string out;
            std::wstring ps_exe = resolve_native_system_exe(L"WindowsPowerShell\\v1.0\\powershell.exe");
            std::wstring cmd = L"\"" + ps_exe + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + tmp_ps + L"\"";
            bool ok = run_hidden_command_capture(cmd, out, 300000);
            DeleteFileW(tmp_ps.c_str());

            std::string crlf;
            for (size_t i = 0; i < out.size(); ++i) {
                if (out[i] == '\n' && (i == 0 || out[i - 1] != '\r')) crlf.push_back('\r');
                crlf.push_back(out[i]);
            }
            log += ok ? utf8_to_wide(crlf) : L"[ERR] Failed to invoke powershell.exe\r\n";
            log += L"\r\nAppx removal finished.\r\n";
        }
    } else if (st->pending_op == UwpOp::RemoveAllUwp) {
        log += st->keep_store_on_remove_all
            ? L"=== Removing ALL Removable UWP Apps (Keeping Microsoft Store & Core Runtimes) ===\r\n"
            : L"=== Removing TRULY ALL Removable UWP Apps (Including Microsoft Store) ===\r\n";

        create_auto_safety_snapshot("Before-Remove-All-UWP");
        log += L"[OK] Saved automatic .w32b safety snapshot before bulk UWP removal.\r\n";

        std::wstring backup_txt = get_appdata_dir() + L"\\uwp_removed_backup.txt";
        std::string script = build_remove_all_uwp_ps_script(st->keep_store_on_remove_all, wide_to_utf8(backup_txt));
        std::wstring tmp_ps = get_appdata_dir() + L"\\w32b_remove_all_uwp.ps1";
        {
            std::ofstream ofs(wide_to_utf8(tmp_ps), std::ios::binary | std::ios::trunc);
            ofs.write(script.data(), static_cast<std::streamsize>(script.size()));
        }

        // Also block Consumer Features & Widgets/Copilot policies so Windows won't silently reinstall bloat
        set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\CloudContent", L"DisableWindowsConsumerFeatures", 1);
        set_uwp_policy_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Dsh", L"AllowNewsAndInterests", 0);
        set_uwp_policy_dword(HKEY_CURRENT_USER,  L"Software\\Policies\\Microsoft\\Windows\\WindowsCopilot", L"TurnOffWindowsCopilot", 1);

        std::string out;
        std::wstring ps_exe = resolve_native_system_exe(L"WindowsPowerShell\\v1.0\\powershell.exe");
        std::wstring cmd = L"\"" + ps_exe + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + tmp_ps + L"\"";
        bool ok = run_hidden_command_capture(cmd, out, 600000);
        DeleteFileW(tmp_ps.c_str());

        std::string crlf;
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i] == '\n' && (i == 0 || out[i - 1] != '\r')) crlf.push_back('\r');
            crlf.push_back(out[i]);
        }
        log += ok ? utf8_to_wide(crlf) : L"[ERR] Failed to invoke powershell.exe\r\n";
        log += L"\r\nInstalled UWP package list backed up to: " + backup_txt + L"\r\n";
        log += L"Anti-reinstall policy applied. Click 'Restore All' to undo policies or re-register built-in manifests.\r\n";
    } else if (st->pending_op == UwpOp::RestoreAll) {
        log += L"=== Restoring All Win32Bridge UWP Renames, IFEO Stubs, Policies & Services ===\r\n";
        auto recs = load_undo_manifest();

        // 1. Restore recorded renames + scan SystemApps for any *.w32b_disabled
        for (const auto& r : recs) {
            if (r.kind == "rename") {
                std::wstring orig = utf8_to_wide(r.target);
                std::wstring dis = utf8_to_wide(r.backup_value);
                if (GetFileAttributesW(dis.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    rename_path_with_acl(dis, orig, "", log);
                }
            } else if (r.kind == "ifeo") {
                delete_ifeo_key_native(utf8_to_wide(r.target));
                log += L"[OK] Removed IFEO block: " + utf8_to_wide(r.target) + L"\r\n";
            } else if (r.kind == "service") {
                SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
                if (scm) {
                    SC_HANDLE svc = OpenServiceW(scm, utf8_to_wide(r.target).c_str(), SERVICE_CHANGE_CONFIG);
                    if (svc) {
                        DWORD start_t = static_cast<DWORD>(strtoul(r.backup_value.c_str(), nullptr, 10));
                        if (start_t == 0 || start_t > SERVICE_DISABLED) start_t = SERVICE_DEMAND_START;
                        if (ChangeServiceConfigW(svc, SERVICE_NO_CHANGE, start_t, SERVICE_NO_CHANGE,
                                                 nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) {
                            log += L"[OK] Restored service: " + utf8_to_wide(r.target) + L"\r\n";
                        }
                        CloseServiceHandle(svc);
                    }
                    CloseServiceHandle(scm);
                }
            }
        }

        // Also sweep catalog for any IFEO entries or .w32b_disabled folders
        for (const auto& c : cat) {
            if (c.exe_name[0] != '\0') {
                std::wstring wexe = utf8_to_wide(c.exe_name);
                std::wstring key = std::wstring(kIfeoBase) + wexe;
                HKEY hk = nullptr;
                if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, key.c_str(), 0, native_reg_sam(KEY_READ), &hk) == ERROR_SUCCESS) {
                    wchar_t m[8] = {};
                    DWORD cb = sizeof(m);
                    bool ours = (RegQueryValueExW(hk, L"Win32BridgeManaged", nullptr, nullptr, reinterpret_cast<LPBYTE>(m), &cb) == ERROR_SUCCESS);
                    RegCloseKey(hk);
                    if (ours) {
                        delete_ifeo_key_native(wexe);
                        log += L"[OK] Cleared IFEO: " + wexe + L"\r\n";
                    }
                }
            }
            for (const auto& dis_p : find_matching_system_paths(c, true)) {
                std::string orig_u8 = strip_disabled_rename_suffix(wide_to_utf8(dis_p));
                if (!orig_u8.empty()) {
                    rename_path_with_acl(dis_p, utf8_to_wide(orig_u8), "", log);
                }
            }
        }

        // Clear policy blocks (WOW64-safe)
        delete_uwp_policy_value(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Dsh", L"AllowNewsAndInterests");
        delete_uwp_policy_value(HKEY_CURRENT_USER,  L"Software\\Policies\\Microsoft\\Windows\\WindowsCopilot", L"TurnOffWindowsCopilot");
        delete_uwp_policy_value(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsCopilot", L"TurnOffWindowsCopilot");
        delete_uwp_policy_value(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\CloudContent", L"DisableWindowsConsumerFeatures");
        delete_uwp_policy_value(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\WindowsStore", L"RemoveWindowsStore");

        save_undo_manifest({});

        if (st->reregister_on_restore) {
            std::string rscript = build_reregister_builtin_uwp_ps_script();
            std::wstring tmp_ps = get_appdata_dir() + L"\\w32b_restore_uwp.ps1";
            {
                std::ofstream ofs(wide_to_utf8(tmp_ps), std::ios::binary | std::ios::trunc);
                ofs.write(rscript.data(), static_cast<std::streamsize>(rscript.size()));
            }
            std::string out;
            std::wstring ps_exe = resolve_native_system_exe(L"WindowsPowerShell\\v1.0\\powershell.exe");
            std::wstring cmd = L"\"" + ps_exe + L"\" -NoProfile -ExecutionPolicy Bypass -File \"" + tmp_ps + L"\"";
            run_hidden_command_capture(cmd, out, 300000);
            DeleteFileW(tmp_ps.c_str());
            std::string crlf;
            for (size_t i = 0; i < out.size(); ++i) {
                if (out[i] == '\n' && (i == 0 || out[i - 1] != '\r')) crlf.push_back('\r');
                crlf.push_back(out[i]);
            }
            log += utf8_to_wide(crlf) + L"\r\n";
        }

        log += L"All reversible Win32Bridge UWP overrides restored.\r\n";
    }

    st->worker_log = log;
    PostMessageW(st->hwnd, WM_UWP_WORK_DONE, 0, 0);
    return 0;
}

void reload_uwp_list(UwpState* st, bool preserve_checks) {
    const auto& cat = uwp_catalog();
    std::vector<bool> old_chk(cat.size(), false);
    if (preserve_checks) {
        int n = ListView_GetItemCount(st->lv);
        for (int i = 0; i < n; ++i) {
            LVITEMW it = {};
            it.mask = LVIF_PARAM;
            it.iItem = i;
            if (ListView_GetItem(st->lv, &it)) {
                size_t idx = static_cast<size_t>(it.lParam);
                if (idx < cat.size()) old_chk[idx] = (ListView_GetCheckState(st->lv, i) != FALSE);
            }
        }
    }

    ListView_DeleteAllItems(st->lv);
    for (size_t i = 0; i < cat.size(); ++i) {
        const auto& c = cat[i];
        if (st->simple_mode && c.tier != UwpSafetyTier::SafeBloat) continue;
        int row = lv_add_row(st->lv, {
            utf8_to_wide(c.display_name),
            utf8_to_wide(uwp_kind_name(c.kind)),
            utf8_to_wide(uwp_tier_name(c.tier)),
            detect_component_status(c),
            utf8_to_wide(c.description)
        }, static_cast<LPARAM>(i));
        if (preserve_checks && old_chk[i]) {
            ListView_SetCheckState(st->lv, row, TRUE);
        }
    }
}

void apply_preset(UwpState* st, int mode) {
    const auto& cat = uwp_catalog();
    int n = ListView_GetItemCount(st->lv);
    for (int row = 0; row < n; ++row) {
        LVITEMW it = {};
        it.mask = LVIF_PARAM;
        it.iItem = row;
        if (!ListView_GetItem(st->lv, &it)) continue;
        size_t i = static_cast<size_t>(it.lParam);
        if (i >= cat.size()) continue;
        bool check = false;
        if (mode == 1) check = (cat[i].tier == UwpSafetyTier::SafeBloat);
        else if (mode == 2) check = (cat[i].tier == UwpSafetyTier::SafeBloat || cat[i].tier == UwpSafetyTier::ReplacedByBridge);
        else if (mode == 3) check = true;
        ListView_SetCheckState(st->lv, row, check ? TRUE : FALSE);
    }
}

void apply_uwp_view_mode(UwpState* st, HWND hwnd) {
    const int y0 = kProHeaderH;
    for (HWND h : st->adv_ctrls) ShowWindow(h, st->simple_mode ? SW_HIDE : SW_SHOW);

    reload_uwp_list(st, false);
    apply_preset(st, 1);

    if (st->simple_mode) {
        SetWindowTextW(st->lbl_top,
            st->is_admin
                ? L"Beginner Safe Mode — Disable checked bloat safely, or click 'Remove ALL UWP Apps...' for a full UWP purge."
                : L"Beginner Safe Mode (Standard User) — Click 'Restart as Admin (UAC)' to disable bloat or remove UWP apps.");
        SetWindowPos(st->lv, nullptr, 14, y0 + 42, 876, 444, SWP_NOZORDER | SWP_NOACTIVATE);

        SetWindowTextW(st->btn_disable,    L"Disable Checked Bloat (Safe)");
        SetWindowTextW(st->btn_remove_all, L"Remove ALL UWP Apps...");
        SetWindowTextW(st->btn_restore,    L"Restore All Defaults");
        SetWindowTextW(st->btn_refresh,    L"Refresh");
        SetWindowTextW(st->btn_mode,       L"Advanced >>");

        SetWindowPos(st->btn_disable,    nullptr, 14,  y0 + 496, 224, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_remove_all, nullptr, 246, y0 + 496, 198, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_restore,    nullptr, 452, y0 + 496, 174, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_refresh,    nullptr, 634, y0 + 496, 98,  34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_mode,       nullptr, 740, y0 + 496, 150, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->lbl_status,     nullptr, 14,  y0 + 542, 876, 20, SWP_NOZORDER | SWP_NOACTIVATE);

        int shown = ListView_GetItemCount(st->lv);
        std::wstring s = L"Showing " + std::to_wstring(shown) + L" safe bloat items. Use 'Remove ALL UWP Apps...' for full Appx sweep or Advanced >> for all 42.";
        SetWindowTextW(st->lbl_status, s.c_str());
    } else {
        SetWindowTextW(st->lbl_top,
            st->is_admin
                ? L"Administrator Mode Active — Disable (IFEO), Rename, Remove Checked, Remove ALL UWP Apps, or Restore."
                : L"Standard User Mode — Click 'Restart as Admin (UAC)' to modify SystemApps, IFEO, Services, or AllUsers Appx:");
        SetWindowPos(st->lv, nullptr, 14, y0 + 76, 876, 286, SWP_NOZORDER | SWP_NOACTIVATE);

        SetWindowTextW(st->btn_disable,    L"Disable Checked (IFEO)");
        SetWindowTextW(st->btn_remove_all, L"Remove ALL UWP Apps...");
        SetWindowTextW(st->btn_restore,    L"Restore All (Undo)");
        SetWindowTextW(st->btn_refresh,    L"Refresh");
        SetWindowTextW(st->btn_mode,       L"Simple <<");

        SetWindowPos(st->btn_refresh,    nullptr, 696, y0 + 42,  92,  26, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_mode,       nullptr, 794, y0 + 42,  96,  26, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_disable,    nullptr, 14,  y0 + 368, 170, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_rename,     nullptr, 190, y0 + 368, 174, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_remove,     nullptr, 370, y0 + 368, 172, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_remove_all, nullptr, 548, y0 + 368, 184, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_restore,    nullptr, 738, y0 + 368, 152, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->lbl_status,     nullptr, 14,  y0 + 548, 876, 20, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowTextW(st->lbl_status, L"Advanced View — All 42 Windows 8-11 UWP components + Full 'Remove ALL UWP Apps' Appx sweep ready.");
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void start_uwp_op(UwpState* st, HWND hwnd, UwpOp op) {
    if (st->busy) return;
    st->selected_indices.clear();
    if (op == UwpOp::RemoveAllUwp) {
        int choice = MessageBoxW(hwnd,
            L"Remove ALL Removable Windows UWP / Appx Apps (All Users + Provisioned)?\n\n"
            L"An automatic .w32b rollback snapshot and full package list backup (%APPDATA%\\Win32Bridge\\uwp_removed_backup.txt) will be saved first.\n\n"
            L"Choose how far to go:\n"
            L"  • Click YES  = Remove ALL UWP Apps, but KEEP Microsoft Store & Core Shell/Runtimes (Recommended)\n"
            L"  • Click NO   = Remove TRULY ALL Removable UWP Apps (INCLUDING Microsoft Store!)\n"
            L"  • Click CANCEL = Do nothing",
            L"Remove ALL UWP Apps — Choose Scope", MB_YESNOCANCEL | MB_ICONWARNING);
        if (choice == IDCANCEL) return;
        st->keep_store_on_remove_all = (choice == IDYES);
    } else if (op == UwpOp::RestoreAll) {
        int ans = MessageBoxW(hwnd,
            L"Restore all Win32Bridge UWP renames, IFEO blocks, services & policies?\n\n"
            L"Click YES to also re-register built-in Windows UWP AppX manifests.\n"
            L"Click NO to restore only Win32Bridge overrides (faster).\n"
            L"Click CANCEL to abort.",
            L"Restore UWP Defaults", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (ans == IDCANCEL) return;
        st->reregister_on_restore = (ans == IDYES);
    } else {
        int n = ListView_GetItemCount(st->lv);
        for (int i = 0; i < n; ++i) {
            if (ListView_GetCheckState(st->lv, i)) {
                LVITEMW it = {};
                it.mask = LVIF_PARAM;
                it.iItem = i;
                if (ListView_GetItem(st->lv, &it)) {
                    st->selected_indices.push_back(static_cast<size_t>(it.lParam));
                }
            }
        }
        if (st->selected_indices.empty()) {
            MessageBoxW(hwnd, L"Please check one or more UWP components first.",
                        L"UWP Component Manager", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (op == UwpOp::Remove) {
            int ans = MessageBoxW(hwnd,
                L"Remove selected UWP Appx & Provisioned packages for All Users?\n\n"
                L"TIP: If you want an instant 1-click undo later, use 'Disable (IFEO)' or 'Rename (.w32b_disabled)' instead.\n\n"
                L"Continue with Appx removal?",
                L"Confirm UWP Package Removal", MB_YESNO | MB_ICONWARNING);
            if (ans != IDYES) return;
        }
    }

    st->busy = true;
    st->pending_op = op;
    EnableWindow(st->btn_disable, FALSE);
    EnableWindow(st->btn_rename, FALSE);
    EnableWindow(st->btn_remove, FALSE);
    EnableWindow(st->btn_remove_all, FALSE);
    EnableWindow(st->btn_restore, FALSE);
    SetWindowTextW(st->lbl_status,
        op == UwpOp::RemoveAllUwp ? L"Removing ALL removable UWP apps (backing up list first, please wait)..."
                                  : L"Working on selected UWP components...");
    SetWindowTextW(st->log_box, L"Executing requested operation, please wait...");

    HANDLE th = CreateThread(nullptr, 0, uwp_worker_thread, st, 0, nullptr);
    if (th) CloseHandle(th);
}

LRESULT CALLBACK uwp_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<UwpState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<UwpState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            st->is_admin = (IsUserAnAdmin() != FALSE);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND tip = create_tooltip(st->hInst, hwnd);

            std::wstring banner = st->is_admin
                ? L"Administrator Mode Active — Disable (IFEO), Rename, Remove Checked, Remove ALL UWP Apps, or Restore."
                : L"Standard User Mode — Click 'Restart as Admin (UAC)' to modify SystemApps, IFEO, Services, or AllUsers Appx:";
            st->lbl_top = CreateWindowExW(0, L"STATIC", banner.c_str(),
                WS_CHILD | WS_VISIBLE | SS_NOPREFIX, 14, 12, st->is_admin ? 876 : 690, 22, hwnd, nullptr, st->hInst, nullptr);

            if (!st->is_admin) {
                HWND btn_adm = CreateWindowExW(0, L"BUTTON", L"Restart as Admin (UAC)",
                    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 712, 8, 178, 28,
                    hwnd, reinterpret_cast<HMENU>(ID_UWP_ADMIN_BTN), st->hInst, nullptr);
                add_tooltip(tip, hwnd, btn_adm,
                    L"Relaunches the UWP Component Manager with Administrator permission (UAC prompt) so Rename, Disable, Remove, and Restore succeed.");
            }

            // Presets row (Advanced) + Refresh / Mode toggle
            HWND p1 = CreateWindowExW(0, L"BUTTON", L"Preset: Safe Bloat", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                14, 42, 165, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_PRESET_BLOAT), st->hInst, nullptr);
            HWND p2 = CreateWindowExW(0, L"BUTTON", L"Preset: Win32Bridge Replaced", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                187, 42, 200, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_PRESET_BRIDGE), st->hInst, nullptr);
            HWND p3 = CreateWindowExW(0, L"BUTTON", L"Select ALL Catalog (42)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                395, 42, 185, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_PRESET_ALL), st->hInst, nullptr);
            HWND p4 = CreateWindowExW(0, L"BUTTON", L"Uncheck All", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                588, 42, 100, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_UNCHECK_ALL), st->hInst, nullptr);
            st->btn_refresh = CreateWindowExW(0, L"BUTTON", L"Refresh", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                696, 42, 92, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_REFRESH), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                794, 42, 96, 26, hwnd, reinterpret_cast<HMENU>(ID_UWP_MODE_TOGGLE), st->hInst, nullptr);

            add_tooltip(tip, hwnd, p1, L"Safest option for beginners: checks only telemetry, Widgets, Copilot, Tips, Bing, Xbox bloat, Clipchamp, and Solitaire.");
            add_tooltip(tip, hwnd, p2, L"Recommended: checks Safe Bloat PLUS UWP apps that Win32Bridge replaces (Settings, Defender UI, Store, Photos, Clock, Snipping Tool, Search).");
            add_tooltip(tip, hwnd, p3, L"Checks EVERY UWP component including ShellExperienceHost & StartMenuExperienceHost. Make sure Open-Shell or Win32Bridge Tray is ready first!");
            add_tooltip(tip, hwnd, p4, L"Clears all checkmarks.");
            add_tooltip(tip, hwnd, st->btn_refresh, L"Re-scans SystemApps folders, IFEO registry keys, and Windows services.");
            add_tooltip(tip, hwnd, st->btn_mode, L"Switch between Beginner Safe Mode (safe bloat only) and Advanced Mode (all 42 UWP components, Rename, Appx Purge & live log).");

            // Component ListView
            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                14, 76, 876, 286, hwnd, reinterpret_cast<HMENU>(ID_UWP_LV), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"UWP Component", 225);
            lv_add_column(st->lv, 1, L"Type", 105);
            lv_add_column(st->lv, 2, L"Safety Tier", 130);
            lv_add_column(st->lv, 3, L"Current State", 145);
            lv_add_column(st->lv, 4, L"What It Does", 250);

            // Action Buttons row (Fluent BS_OWNERDRAW)
            st->btn_disable = CreateWindowExW(0, L"BUTTON", L"Disable Checked (IFEO)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                14, 368, 170, 32, hwnd, reinterpret_cast<HMENU>(ID_UWP_ACT_DISABLE), st->hInst, nullptr);
            st->btn_rename = CreateWindowExW(0, L"BUTTON", L"Rename (.w32b_disabled)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                190, 368, 174, 32, hwnd, reinterpret_cast<HMENU>(ID_UWP_ACT_RENAME), st->hInst, nullptr);
            st->btn_remove = CreateWindowExW(0, L"BUTTON", L"Remove Checked (Appx)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                370, 368, 172, 32, hwnd, reinterpret_cast<HMENU>(ID_UWP_ACT_REMOVE), st->hInst, nullptr);
            st->btn_remove_all = CreateWindowExW(0, L"BUTTON", L"Remove ALL UWP Apps...", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                548, 368, 184, 32, hwnd, reinterpret_cast<HMENU>(ID_UWP_ACT_REMOVE_ALL), st->hInst, nullptr);
            st->btn_restore = CreateWindowExW(0, L"BUTTON", L"Restore All (Undo)", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                738, 368, 152, 32, hwnd, reinterpret_cast<HMENU>(ID_UWP_ACT_RESTORE), st->hInst, nullptr);

            add_tooltip(tip, hwnd, st->btn_disable,
                L"SAFEST & REVERSIBLE: Blocks selected UWP executables via Windows IFEO Debugger stub, disables selected services (saving original start type), and sets anti-bloat policies. Zero files deleted!");
            add_tooltip(tip, hwnd, st->btn_rename,
                L"REVERSIBLE RENAME: Stops selected SystemApps (like ShellExperienceHost or SystemSettings.exe) and renames them to *.w32b_disabled so Windows cannot spawn them. Files stay intact for 1-click Restore.");
            add_tooltip(tip, hwnd, st->btn_remove,
                L"REMOVE CHECKED: Uninstalls checked Appx & Provisioned packages for All Users via PowerShell.");
            add_tooltip(tip, hwnd, st->btn_remove_all,
                L"FULL UWP SWEEP: Automatically saves a .w32b snapshot + package backup list, then uninstalls & deprovisions ALL removable UWP apps on Windows (optionally keeping or removing Microsoft Store).");
            add_tooltip(tip, hwnd, st->btn_restore,
                L"1-CLICK UNDO: Renames every *.w32b_disabled folder/exe back, removes all Win32Bridge IFEO blocks and policies, restores services, and optionally re-registers built-in Windows Appx manifests.");

            // Live Action Log (Advanced)
            st->log_box = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                L"Tip: Hover over any button above for a plain-English explanation.\r\n"
                L"Use 'Disable Checked (IFEO)' for instant 1-click undo, or 'Remove ALL UWP Apps...' for a full system-wide Appx & Provisioned sweep (with automatic backup).",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL,
                14, 408, 876, 134, hwnd, reinterpret_cast<HMENU>(ID_UWP_LOG), st->hInst, nullptr);

            st->adv_ctrls = {p1, p2, p3, p4, st->btn_rename, st->btn_remove, st->log_box};

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready — 42 Windows 8-11 UWP components cataloged + Full UWP sweep ready.",
                WS_CHILD | WS_VISIBLE, 14, 548, 876, 20, hwnd, reinterpret_cast<HMENU>(ID_UWP_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->lbl_top, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(st->log_box, WM_SETFONT, reinterpret_cast<WPARAM>(get_mono_font()), TRUE);

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->simple_mode = cfg.simple_mode;
            apply_window_theme(hwnd, cfg.theme_mode);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!dis) break;
            UINT id = dis->CtlID;
            if (id == ID_UWP_ACT_REMOVE_ALL) {
                FillRect(dis->hDC, &dis->rcItem, get_canvas_brush());
                draw_pro_button(dis, RGB(196, 43, 28), RGB(164, 30, 18), RGB(255, 255, 255), 8, get_fluent_font(12, FW_SEMIBOLD));
                return TRUE;
            }
            if (id == ID_UWP_ACT_DISABLE || id == ID_UWP_ADMIN_BTN) {
                draw_fluent_button(dis, FluentBtnStyle::Accent, false);
                return TRUE;
            }
            if (id == ID_UWP_ACT_RESTORE) {
                FillRect(dis->hDC, &dis->rcItem, get_canvas_brush());
                draw_pro_button(dis, RGB(16, 138, 86), RGB(14, 118, 72), RGB(255, 255, 255), 8, get_fluent_font(12, FW_SEMIBOLD));
                return TRUE;
            }
            draw_fluent_button(dis, FluentBtnStyle::Standard, false);
            return TRUE;
        }

        case WM_UWP_APPLY_MODE:
            apply_uwp_view_mode(st, hwnd);
            return 0;

        case WM_UWP_WORK_DONE:
            st->busy = false;
            EnableWindow(st->btn_disable, TRUE);
            EnableWindow(st->btn_rename, TRUE);
            EnableWindow(st->btn_remove, TRUE);
            EnableWindow(st->btn_remove_all, TRUE);
            EnableWindow(st->btn_restore, TRUE);
            SetWindowTextW(st->log_box, st->worker_log.c_str());
            reload_uwp_list(st, true);
            SetWindowTextW(st->lbl_status,
                st->pending_op == UwpOp::RemoveAllUwp
                    ? L"Bulk UWP removal completed! Package backup saved in %APPDATA%\\Win32Bridge\\uwp_removed_backup.txt."
                    : (st->simple_mode ? L"Done! Changes applied safely (click 'Restore All Defaults' anytime to undo)."
                                       : L"Operation completed. Review log above."));
            if (st->pending_op == UwpOp::RemoveAllUwp && st->simple_mode) {
                MessageBoxW(hwnd,
                    L"Bulk UWP removal finished!\n\nA backup list of removed packages was saved to %APPDATA%\\Win32Bridge\\uwp_removed_backup.txt along with an automatic .w32b rollback snapshot.",
                    L"Remove ALL UWP Apps Complete", MB_OK | MB_ICONINFORMATION);
            }
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_UWP_ADMIN_BTN:
                    ShellExecuteW(hwnd, L"runas", get_exe_path().c_str(), L"--applet uwp", nullptr, SW_SHOWNORMAL);
                    DestroyWindow(hwnd);
                    break;
                case ID_UWP_MODE_TOGGLE:
                    st->simple_mode = !st->simple_mode;
                    apply_uwp_view_mode(st, hwnd);
                    break;
                case ID_UWP_PRESET_BLOAT:  apply_preset(st, 1); break;
                case ID_UWP_PRESET_BRIDGE: apply_preset(st, 2); break;
                case ID_UWP_PRESET_ALL: {
                    int ans = MessageBoxW(hwnd,
                        L"This selects ALL 42 UWP components including StartMenuExperienceHost and ShellExperienceHost.\n\n"
                        L"Before renaming or disabling StartMenuExperienceHost, make sure you have a classic Win32 Start Menu (like Open-Shell) or Win32Bridge Tray Companion ready.\n\n"
                        L"Check all components?",
                        L"Select All UWP Components", MB_YESNO | MB_ICONWARNING);
                    if (ans == IDYES) apply_preset(st, 3);
                    break;
                }
                case ID_UWP_UNCHECK_ALL:    apply_preset(st, 0); break;
                case ID_UWP_REFRESH:        reload_uwp_list(st, true); break;
                case ID_UWP_ACT_DISABLE:    start_uwp_op(st, hwnd, UwpOp::Disable); break;
                case ID_UWP_ACT_RENAME:     start_uwp_op(st, hwnd, UwpOp::Rename); break;
                case ID_UWP_ACT_REMOVE:     start_uwp_op(st, hwnd, UwpOp::Remove); break;
                case ID_UWP_ACT_REMOVE_ALL: start_uwp_op(st, hwnd, UwpOp::RemoveAllUwp); break;
                case ID_UWP_ACT_RESTORE:    start_uwp_op(st, hwnd, UwpOp::RestoreAll); break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_applet_uwp_manager(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = uwp_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_UwpManager";
    RegisterClassExW(&wc);

    UwpState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — UWP Component Manager (Rename / Disable / Remove / Restore)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 920, 616, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"UWP Component Manager",
        L"Safely disable unwanted Windows bloat or switch to Advanced for all 42 UWP components",
        false);
    SendMessageW(hwnd, WM_UWP_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
