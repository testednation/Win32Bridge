#ifdef _WIN32

#include "w32b/registry.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <fstream>
#include <sstream>

namespace w32b {

static const wchar_t* kBridgeMarkerValue = L"Win32BridgeManaged";

static bool is_group_enabled(ProtocolGroup g, const UserConfig& cfg) {
    switch (g) {
        case ProtocolGroup::Settings:     return cfg.redirect_settings;
        case ProtocolGroup::ShellFlyouts: return cfg.redirect_flyouts;
        case ProtocolGroup::InboxApps:    return cfg.redirect_inbox_apps;
        case ProtocolGroup::EdgeRedirect: return cfg.redirect_edge;
        case ProtocolGroup::BloatAndRisk: return cfg.block_bloat_and_risk;
    }
    return false;
}

static std::wstring read_reg_sz(HKEY root, const std::wstring& subkey, const wchar_t* value_name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_READ, &hk) != ERROR_SUCCESS) return {};
    DWORD type = 0;
    DWORD cb = 0;
    std::wstring out;
    if (RegQueryValueExW(hk, value_name, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && cb > 0) {
        out.resize(cb / sizeof(wchar_t));
        if (RegQueryValueExW(hk, value_name, nullptr, &type, reinterpret_cast<LPBYTE>(&out[0]), &cb) == ERROR_SUCCESS) {
            while (!out.empty() && out.back() == L'\0') out.pop_back();
        } else {
            out.clear();
        }
    }
    RegCloseKey(hk);
    return out;
}

static bool write_reg_sz(HKEY hk, const wchar_t* name, const std::wstring& value) {
    DWORD cb = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), cb) == ERROR_SUCCESS;
}

static std::wstring escape_reg_string(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 16);
    for (wchar_t c : s) {
        if (c == L'\\' || c == L'"') out.push_back(L'\\');
        out.push_back(c);
    }
    return out;
}

std::vector<SchemeStatus> inspect_protocol_statuses(const std::wstring& dispatch_exe_path) {
    std::vector<SchemeStatus> results;
    std::wstring lower_exe = dispatch_exe_path;
    for (auto& c : lower_exe) c = static_cast<wchar_t>(towlower(c));

    for (const auto& ms : managed_schemes()) {
        SchemeStatus st;
        st.scheme = ms.scheme;
        st.group = ms.group;
        st.description = ms.description;

        std::wstring wscheme = utf8_to_wide(ms.scheme);
        std::wstring hkcu_cmd = read_reg_sz(HKEY_CURRENT_USER,
                                            L"Software\\Classes\\" + wscheme + L"\\shell\\open\\command",
                                            nullptr);
        std::wstring marker = read_reg_sz(HKEY_CURRENT_USER,
                                          L"Software\\Classes\\" + wscheme,
                                          kBridgeMarkerValue);

        if (!hkcu_cmd.empty()) {
            st.current_command = hkcu_cmd;
        } else {
            std::wstring hkcr_cmd = read_reg_sz(HKEY_CLASSES_ROOT,
                                                wscheme + L"\\shell\\open\\command",
                                                nullptr);
            if (!hkcr_cmd.empty()) {
                st.current_command = hkcr_cmd;
            } else {
                std::wstring del_exec = read_reg_sz(HKEY_CLASSES_ROOT,
                                                    wscheme + L"\\shell\\open\\command",
                                                    L"DelegateExecute");
                if (!del_exec.empty()) {
                    st.current_command = L"[UWP DelegateExecute " + del_exec + L"]";
                } else {
                    st.current_command = L"[Windows Default / Unregistered]";
                }
            }
        }

        std::wstring lower_cmd = hkcu_cmd;
        for (auto& c : lower_cmd) c = static_cast<wchar_t>(towlower(c));
        st.redirected_to_bridge = (!marker.empty()) ||
                                  (!lower_cmd.empty() && lower_cmd.find(L"msdispatch.exe") != std::wstring::npos);

        results.push_back(std::move(st));
    }
    return results;
}

static void save_backup_snapshot(const std::vector<SchemeStatus>& before) {
    std::wstring backup_dir = get_appdata_dir() + L"\\backups";
    CreateDirectoryW(backup_dir.c_str(), nullptr);

    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t fname[128] = {};
    swprintf(fname, sizeof(fname) / sizeof(fname[0]),
             L"%s\\backup_%04u%02u%02u_%02u%02u%02u.txt",
             backup_dir.c_str(), st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    std::ofstream ofs(wide_to_utf8(fname), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return;
    ofs << "# Win32Bridge Pre-Install Protocol Snapshot\n";
    for (const auto& item : before) {
        ofs << item.scheme << " = " << wide_to_utf8(item.current_command) << "\n";
    }
}

bool install_protocol_handlers(const std::wstring& dispatch_exe_path,
                               const UserConfig& cfg,
                               int& installed_count,
                               std::wstring& status_msg) {
    installed_count = 0;
    auto before = inspect_protocol_statuses(dispatch_exe_path);
    save_backup_snapshot(before);

    std::wstring cmd_value = L"\"" + dispatch_exe_path + L"\" \"%1\"";

    for (const auto& ms : managed_schemes()) {
        std::wstring wscheme = utf8_to_wide(ms.scheme);
        std::wstring base_key = L"Software\\Classes\\" + wscheme;

        if (!is_group_enabled(ms.group, cfg)) {
            // If previously managed by Win32Bridge and now unchecked, remove override
            if (!read_reg_sz(HKEY_CURRENT_USER, base_key, kBridgeMarkerValue).empty()) {
                RegDeleteTreeW(HKEY_CURRENT_USER, base_key.c_str());
            }
            continue;
        }

        HKEY hk_base = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, base_key.c_str(), 0, nullptr, 0,
                            KEY_WRITE, nullptr, &hk_base, nullptr) != ERROR_SUCCESS) {
            continue;
        }

        write_reg_sz(hk_base, nullptr, L"URL:" + wscheme + L" (Win32Bridge)");
        write_reg_sz(hk_base, L"URL Protocol", L"");
        write_reg_sz(hk_base, kBridgeMarkerValue, L"1");

        HKEY hk_cmd = nullptr;
        if (RegCreateKeyExW(hk_base, L"shell\\open\\command", 0, nullptr, 0,
                            KEY_WRITE, nullptr, &hk_cmd, nullptr) == ERROR_SUCCESS) {
            write_reg_sz(hk_cmd, nullptr, cmd_value);
            // Explicitly set empty DelegateExecute so ShellExecuteEx does not fall through
            // to HKLM/UWP ImmersiveShell DelegateExecute on ms-settings: and shell flyouts
            write_reg_sz(hk_cmd, L"DelegateExecute", L"");
            RegCloseKey(hk_cmd);
            ++installed_count;
        }
        RegCloseKey(hk_base);
    }

    status_msg = L"Installed " + std::to_wstring(installed_count) +
                 L" HKCU protocol handlers (snapshot backed up to %APPDATA%\\Win32Bridge\\backups).";
    return installed_count > 0;
}

bool uninstall_protocol_handlers(int& removed_count, std::wstring& status_msg) {
    removed_count = 0;
    for (const auto& ms : managed_schemes()) {
        std::wstring wscheme = utf8_to_wide(ms.scheme);
        std::wstring base_key = L"Software\\Classes\\" + wscheme;
        if (!read_reg_sz(HKEY_CURRENT_USER, base_key, kBridgeMarkerValue).empty()) {
            if (RegDeleteTreeW(HKEY_CURRENT_USER, base_key.c_str()) == ERROR_SUCCESS) {
                ++removed_count;
            }
        }
    }
    status_msg = L"Removed " + std::to_wstring(removed_count) +
                 L" Win32Bridge HKCU protocol overrides (Windows defaults restored).";
    return true;
}

bool export_registry_file(const std::wstring& reg_file_path,
                          const std::wstring& dispatch_exe_path,
                          const UserConfig& cfg,
                          bool machine_scope) {
    std::ofstream ofs(wide_to_utf8(reg_file_path), std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;

    const std::string root = machine_scope
                                 ? "HKEY_LOCAL_MACHINE\\SOFTWARE\\Classes\\"
                                 : "HKEY_CURRENT_USER\\Software\\Classes\\";
    std::string escaped_cmd = wide_to_utf8(escape_reg_string(L"\"" + dispatch_exe_path + L"\" \"%1\""));

    ofs << "Windows Registry Editor Version 5.00\r\n\r\n";
    ofs << "; Generated by Win32Bridge — Pure Win32 ms-* Protocol Replacement Suite\r\n\r\n";

    for (const auto& ms : managed_schemes()) {
        if (!is_group_enabled(ms.group, cfg)) continue;
        ofs << "[" << root << ms.scheme << "]\r\n";
        ofs << "@=\"URL:" << ms.scheme << " (Win32Bridge)\"\r\n";
        ofs << "\"URL Protocol\"=\"\"\r\n";
        ofs << "\"Win32BridgeManaged\"=\"1\"\r\n\r\n";
        ofs << "[" << root << ms.scheme << "\\shell\\open\\command]\r\n";
        ofs << "@=\"" << escaped_cmd << "\"\r\n";
        ofs << "\"DelegateExecute\"=\"\"\r\n\r\n";
    }
    return ofs.good();
}

} // namespace w32b

#endif // _WIN32
