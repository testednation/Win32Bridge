#pragma once

#ifdef _WIN32

#include "w32b/routes.h"
#include "w32b/config.h"
#include <string>
#include <vector>

namespace w32b {

struct SchemeStatus {
    std::string scheme;
    ProtocolGroup group;
    std::string description;
    bool redirected_to_bridge = false;
    std::wstring current_command;
};

// Inspect HKCU/HKCR status of every managed protocol scheme
std::vector<SchemeStatus> inspect_protocol_statuses(const std::wstring& dispatch_exe_path);

// Backup existing HKCU\Software\Classes\<scheme> values to %APPDATA%\Win32Bridge\backups
// and install Win32Bridge protocol handlers for enabled groups in cfg.
bool install_protocol_handlers(const std::wstring& dispatch_exe_path,
                               const UserConfig& cfg,
                               int& installed_count,
                               std::wstring& status_msg);

// Remove Win32Bridge HKCU\Software\Classes\<scheme> overrides (restoring Windows defaults)
bool uninstall_protocol_handlers(int& removed_count, std::wstring& status_msg);

// Export a human-readable Windows Registry Editor (.reg) file for offline/HKLM deployment
bool export_registry_file(const std::wstring& reg_file_path,
                          const std::wstring& dispatch_exe_path,
                          const UserConfig& cfg,
                          bool machine_scope = false);

} // namespace w32b

#endif // _WIN32
