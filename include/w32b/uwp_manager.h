#pragma once

#include <string>
#include <vector>

namespace w32b {

enum class UwpKind {
    SystemAppHost,   // C:\Windows\SystemApps\* or ImmersiveControlPanel (supports Rename + IFEO Disable + Restore)
    InboxStoreApp,   // AppxPackage / AppxProvisionedPackage (supports Disable IFEO + Remove Appx + Rename if folder exists)
    BackgroundSvc    // UWP-related Windows Service (supports Disable + Restore start type)
};

enum class UwpSafetyTier {
    SafeBloat,       // Telemetry, Tips, Feedback, Widgets, Copilot, Bing, Xbox bloat
    ReplacedByBridge,// Components with direct Win32Bridge replacements (Settings, Defender UI, ScreenClip, Clock, Store, Photos, Search)
    AdvancedShell    // Core Win10/11 shell hosts (ShellExperienceHost, StartMenuExperienceHost, LockApp, AppXSvc) — use with classic shell
};

struct UwpComponent {
    const char* id;            // Stable key (e.g. "system_settings")
    const char* display_name;  // Human-friendly name
    UwpKind kind;
    UwpSafetyTier tier;
    const char* exe_name;      // Executable for IFEO disable / process stop (e.g. "SystemSettings.exe"), or ""
    const char* appx_pattern;  // Wildcard for AppxPackage / SystemApps folder (e.g. "Microsoft.WindowsStore*")
    const char* system_path;   // Optional direct path under %SystemRoot% (e.g. "ImmersiveControlPanel" or "SystemApps")
    const char* service_name;  // Optional Windows service name (e.g. "InstallService")
    const char* description;   // Beginner-friendly plain-English explanation
};

// Full catalog of Windows 8/8.1/10/11 UWP components, SystemApps, Inbox Store apps, and services
const std::vector<UwpComponent>& uwp_catalog();

const char* uwp_kind_name(UwpKind kind);
const char* uwp_tier_name(UwpSafetyTier tier);

// Compute safe reversible disabled path: "<path>.w32b_disabled"
std::string make_disabled_rename_path(const std::string& original_path);

// Strip ".w32b_disabled" suffix if present; returns empty string if not a Win32Bridge-renamed path
std::string strip_disabled_rename_suffix(const std::string& disabled_path);

// Validate an Appx wildcard pattern before passing to PowerShell (prevents command injection)
bool is_safe_appx_pattern(const std::string& pattern);

// Build PowerShell Remove-AppxPackage + Remove-AppxProvisionedPackage script for a list of safe patterns
std::string build_appx_removal_ps_script(const std::vector<std::string>& appx_patterns);

// Build PowerShell script to remove ALL removable UWP/Appx & Provisioned packages (with automatic manifest backup)
// If keep_store_and_runtimes is true, keeps Microsoft Store / DesktopAppInstaller / core shell hosts;
// if false, removes truly all removable non-framework UWP apps including Store.
std::string build_remove_all_uwp_ps_script(bool keep_store_and_runtimes, const std::string& backup_log_path);

// Build PowerShell script to re-register built-in Windows Appx packages from SystemApps/WindowsApps manifests
std::string build_reregister_builtin_uwp_ps_script();

// Persistent undo manifest entry for renamed paths & modified services
struct UwpUndoRecord {
    std::string kind;          // "rename", "ifeo", "service"
    std::string target;        // original path, exe name, or service name
    std::string backup_value;  // renamed path or original service start type
};

std::string serialize_uwp_undo_records(const std::vector<UwpUndoRecord>& records);
std::vector<UwpUndoRecord> parse_uwp_undo_records(const std::string& text);

} // namespace w32b
