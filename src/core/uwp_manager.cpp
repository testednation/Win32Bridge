#include "w32b/uwp_manager.h"

#include <cctype>
#include <sstream>

namespace w32b {

const char* uwp_kind_name(UwpKind kind) {
    switch (kind) {
        case UwpKind::SystemAppHost: return "SystemApp Host";
        case UwpKind::InboxStoreApp: return "Store / UWP App";
        case UwpKind::BackgroundSvc: return "UWP Service";
    }
    return "Other";
}

const char* uwp_tier_name(UwpSafetyTier tier) {
    switch (tier) {
        case UwpSafetyTier::SafeBloat:        return "Safe (Bloat)";
        case UwpSafetyTier::ReplacedByBridge: return "Win32Bridge Replaced";
        case UwpSafetyTier::AdvancedShell:    return "Advanced (Shell)";
    }
    return "Unknown";
}

const std::vector<UwpComponent>& uwp_catalog() {
    static const std::vector<UwpComponent> kCatalog = {
        // =====================================================================
        // 1. Safe / Bloat UWP & WebView2 Components
        // =====================================================================
        {"widgets", "Windows Widgets (WebExperience)", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "Widgets.exe", "MicrosoftWindows.Client.WebExperience*", "", "",
         "News/weather WebView2 board on the taskbar. Safe to disable or remove."},
        {"copilot", "Windows Copilot", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "Copilot.exe", "Microsoft.Copilot*", "", "",
         "Built-in Copilot AI sidebar app. Safe to disable or remove."},
        {"cortana", "Cortana", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "SearchUI.exe", "Microsoft.549981C3F5F10*", "", "",
         "Legacy Cortana assistant package. Safe to remove."},
        {"tips", "Get Started / Tips", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.Getstarted*", "", "",
         "Windows onboarding Tips & nag prompts. Safe to remove."},
        {"gethelp", "Get Help / Contact Support", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.GetHelp*", "", "",
         "Modern Microsoft Support UWP app. Safe to remove."},
        {"feedback", "Feedback Hub", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "PilotshubApp.exe", "Microsoft.WindowsFeedbackHub*", "", "",
         "Windows telemetry & feedback submission UWP app. Safe to remove."},
        {"bing_news", "Bing News", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.BingNews*", "", "",
         "Preinstalled MSN/Bing News app. Safe to remove."},
        {"bing_weather", "Bing Weather", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.BingWeather*", "", "",
         "Preinstalled MSN/Bing Weather app. Safe to remove."},
        {"yourphone", "Phone Link (YourPhone)", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "PhoneExperienceHost.exe", "Microsoft.YourPhone*", "", "",
         "Background mobile phone sync UWP app. Safe to remove."},
        {"xbox_gamebar", "Xbox Game Bar (GamingOverlay)", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "GameBar.exe", "Microsoft.XboxGamingOverlay*", "", "",
         "Win+G overlay & GameDVR UWP host. Safe to disable or remove."},
        {"xbox_apps", "Xbox App & Identity Suite", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.Xbox*", "", "",
         "Xbox companion, identity, and TCUI UWP packages. Safe to remove if not using Xbox PC."},
        {"gaming_app", "Microsoft Gaming App", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.GamingApp*", "", "",
         "Xbox/Game Pass store frontend. Safe to remove."},
        {"clipchamp", "Clipchamp Video Editor", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Clipchamp.Clipchamp*", "", "",
         "Bundled web-based video editor. Safe to remove."},
        {"solitaire", "Microsoft Solitaire Collection", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.MicrosoftSolitaireCollection*", "", "",
         "Ad-supported preinstalled card games. Safe to remove."},
        {"mixed_reality", "Mixed Reality Portal", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.MixedReality.Portal*", "", "",
         "VR/Mixed Reality UWP app. Safe to remove."},
        {"content_delivery", "Content Delivery Manager (Ads/Spotlight)", UwpKind::SystemAppHost, UwpSafetyTier::SafeBloat,
         "", "Microsoft.Windows.ContentDeliveryManager*", "SystemApps", "",
         "Silently installs suggested Store apps & lockscreen ads. Safe to rename/disable."},
        {"people_host", "People Experience Host", UwpKind::SystemAppHost, UwpSafetyTier::SafeBloat,
         "PeopleExperienceHost.exe", "Microsoft.Windows.PeopleExperienceHost*", "SystemApps", "",
         "My People taskbar flyout host. Safe to rename/disable."},
        {"maps", "Windows Maps", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.WindowsMaps*", "", "",
         "Preinstalled UWP Maps app. Safe to remove."},
        {"todos", "Microsoft To Do", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.Todos*", "", "",
         "Bundled Microsoft To Do UWP app. Safe to remove."},
        {"sticky_notes", "Sticky Notes (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::SafeBloat,
         "", "Microsoft.MicrosoftStickyNotes*", "", "",
         "UWP Sticky Notes app. Safe to remove."},

        // =====================================================================
        // 2. UWP Components Directly Replaced by Win32Bridge
        // =====================================================================
        {"system_settings", "Modern Settings App (SystemSettings.exe)", UwpKind::SystemAppHost, UwpSafetyTier::ReplacedByBridge,
         "SystemSettings.exe", "windows.immersivecontrolpanel*", "ImmersiveControlPanel", "",
         "Modern UWP Settings app. Replaced by Win32Bridge Control Center & classic CPLs."},
        {"sec_health_ui", "Windows Security Modern UI (SecHealthUI)", UwpKind::SystemAppHost, UwpSafetyTier::ReplacedByBridge,
         "SecHealthUI.exe", "Microsoft.Windows.SecHealthUI*", "SystemApps", "",
         "Modern Defender XAML UI (does NOT disable antivirus engine). Replaced by Win32Bridge Defender WMI."},
        {"windows_store", "Microsoft Store", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "WinStore.App.exe", "Microsoft.WindowsStore*", "", "",
         "UWP Microsoft Store. Replaced by Win32Bridge winget Package Store."},
        {"photos", "Microsoft Photos (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "PhotosApp.exe", "Microsoft.Windows.Photos*", "", "",
         "Modern UWP Photos app. Replaced by Win32Bridge Native WIC Photo Viewer."},
        {"clock", "Windows Clock & Alarms (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "Time.exe", "Microsoft.WindowsAlarms*", "", "",
         "Modern UWP Clock/Alarms. Replaced by Win32Bridge Clock, Stopwatch & Timer."},
        {"screen_sketch", "Snipping Tool / Screen Sketch (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "ScreenClippingHost.exe", "Microsoft.ScreenSketch*", "", "",
         "Modern Snipping Tool. Replaced by Win32Bridge Screen Clipper."},
        {"calculator", "Windows Calculator (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "CalculatorApp.exe", "Microsoft.WindowsCalculator*", "", "",
         "Modern UWP Calculator. Can be replaced with classic Win32 calc.exe."},
        {"paint_uwp", "Paint (Win11 UWP/WinUI)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "", "Microsoft.Paint*", "", "",
         "Modern WinUI Paint package. Can be replaced with classic mspaint.exe."},
        {"camera", "Windows Camera (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "", "Microsoft.WindowsCamera*", "", "",
         "Modern UWP Camera app."},
        {"sound_recorder", "Sound Recorder (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "", "Microsoft.WindowsSoundRecorder*", "", "",
         "Modern UWP Sound Recorder app."},
        {"media_player", "Media Player / Groove / Movies & TV", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "", "Microsoft.Zune*", "", "",
         "UWP Groove Music / Media Player & Movies & TV apps."},
        {"mail_calendar", "Mail & Calendar (UWP)", UwpKind::InboxStoreApp, UwpSafetyTier::ReplacedByBridge,
         "", "Microsoft.WindowsCommunicationsApps*", "", "",
         "Bundled UWP Mail & Calendar apps."},
        {"search_host", "Windows Search UWP Host (SearchHost/SearchApp)", UwpKind::SystemAppHost, UwpSafetyTier::ReplacedByBridge,
         "SearchHost.exe", "Microsoft.Windows.Search*", "SystemApps", "",
         "Web-powered taskbar search host. Replaced by Win32Bridge Safe Local Search or Open-Shell."},

        // =====================================================================
        // 3. Advanced Core Shell Hosts & UWP Services
        // =====================================================================
        {"shell_exp_host", "ShellExperienceHost (Taskbar Flyouts)", UwpKind::SystemAppHost, UwpSafetyTier::AdvancedShell,
         "ShellExperienceHost.exe", "Microsoft.Windows.ShellExperienceHost*", "SystemApps", "",
         "Hosts Win10/11 XAML taskbar flyouts. Only rename/disable if using Win32Bridge Tray Companion!"},
        {"start_menu_host", "StartMenuExperienceHost (Modern Start Menu)", UwpKind::SystemAppHost, UwpSafetyTier::AdvancedShell,
         "StartMenuExperienceHost.exe", "Microsoft.Windows.StartMenuExperienceHost*", "SystemApps", "",
         "Hosts Win10/11 Start Menu. Only rename/disable if Open-Shell or another Win32 Start Menu is installed!"},
        {"lock_app", "Windows LockApp (Lock Screen)", UwpKind::SystemAppHost, UwpSafetyTier::AdvancedShell,
         "LockApp.exe", "Microsoft.LockApp*", "SystemApps", "",
         "Modern UWP lock screen overlay before login prompt."},
        {"cloud_exp_host", "CloudExperienceHost (OOBE / Account Nags)", UwpKind::SystemAppHost, UwpSafetyTier::AdvancedShell,
         "CloudExperienceHostBroker.exe", "Microsoft.Windows.CloudExperienceHost*", "SystemApps", "",
         "Hosts Microsoft Account & OOBE 'Finish setting up your PC' screens."},
        {"svc_store_install", "Microsoft Store Install Service (InstallService)", UwpKind::BackgroundSvc, UwpSafetyTier::ReplacedByBridge,
         "", "", "", "InstallService",
         "Background service for Microsoft Store app installations."},
        {"svc_clip", "Client License Service (ClipSVC)", UwpKind::BackgroundSvc, UwpSafetyTier::AdvancedShell,
         "", "", "", "ClipSVC",
         "Store app licensing infrastructure service. Disabling blocks Store UWP apps from launching."},
        {"svc_wpn", "Windows Push Notifications Service (WpnService)", UwpKind::BackgroundSvc, UwpSafetyTier::SafeBloat,
         "", "", "", "WpnService",
         "Modern toast & tile push notification service."},
        {"svc_diagtrack", "Connected User Experiences & Telemetry (DiagTrack)", UwpKind::BackgroundSvc, UwpSafetyTier::SafeBloat,
         "", "", "", "DiagTrack",
         "Windows diagnostic telemetry upload service. Safe to disable."},
        {"svc_appx", "AppX Deployment Service (AppXSvc)", UwpKind::BackgroundSvc, UwpSafetyTier::AdvancedShell,
         "", "", "", "AppXSvc",
         "Core UWP/MSIX installer service (Advanced — disabling prevents installing/updating MSIX/UWP packages)."},
    };
    return kCatalog;
}

static const char* kDisabledSuffix = ".w32b_disabled";

std::string make_disabled_rename_path(const std::string& original_path) {
    if (original_path.empty()) return {};
    std::string clean = original_path;
    while (!clean.empty() && (clean.back() == '\\' || clean.back() == '/')) {
        clean.pop_back();
    }
    if (clean.empty()) return {};
    const std::string suf = kDisabledSuffix;
    if (clean.size() >= suf.size() &&
        clean.compare(clean.size() - suf.size(), suf.size(), suf) == 0) {
        return clean;
    }
    return clean + suf;
}

std::string strip_disabled_rename_suffix(const std::string& disabled_path) {
    const std::string suf = kDisabledSuffix;
    if (disabled_path.size() <= suf.size()) return {};
    if (disabled_path.compare(disabled_path.size() - suf.size(), suf.size(), suf) != 0) {
        return {};
    }
    return disabled_path.substr(0, disabled_path.size() - suf.size());
}

bool is_safe_appx_pattern(const std::string& pattern) {
    if (pattern.empty() || pattern.size() > 128) return false;
    for (unsigned char c : pattern) {
        if (!std::isalnum(c) && c != '.' && c != '-' && c != '_' && c != '*') {
            return false;
        }
    }
    return true;
}

std::string build_appx_removal_ps_script(const std::vector<std::string>& appx_patterns) {
    std::ostringstream ps;
    ps << "$ErrorActionPreference='Continue';\n";
    for (const auto& pat : appx_patterns) {
        if (!is_safe_appx_pattern(pat)) continue;
        ps << "Write-Output '--- Removing Appx: " << pat << " ---';\n"
           << "Get-AppxPackage -AllUsers -Name '" << pat << "' | ForEach-Object { "
           << "Write-Output ('Removing ' + $_.PackageFullName); "
           << "Remove-AppxPackage -AllUsers -Package $_.PackageFullName -ErrorAction SilentlyContinue };\n"
           << "Get-AppxProvisionedPackage -Online | Where-Object { $_.DisplayName -like '" << pat << "' } | ForEach-Object { "
           << "Write-Output ('Deprovisioning ' + $_.PackageName); "
           << "Remove-AppxProvisionedPackage -Online -PackageName $_.PackageName -ErrorAction SilentlyContinue };\n";
    }
    return ps.str();
}

std::string serialize_uwp_undo_records(const std::vector<UwpUndoRecord>& records) {
    std::ostringstream oss;
    oss << "# Win32Bridge UWP Undo Manifest v1\n";
    for (const auto& r : records) {
        oss << r.kind << "|" << r.target << "|" << r.backup_value << "\n";
    }
    return oss.str();
}

std::vector<UwpUndoRecord> parse_uwp_undo_records(const std::string& text) {
    std::vector<UwpUndoRecord> out;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        size_t p1 = line.find('|');
        if (p1 == std::string::npos) continue;
        size_t p2 = line.find('|', p1 + 1);
        if (p2 == std::string::npos) continue;
        UwpUndoRecord r;
        r.kind = line.substr(0, p1);
        r.target = line.substr(p1 + 1, p2 - p1 - 1);
        r.backup_value = line.substr(p2 + 1);
        if (!r.kind.empty() && !r.target.empty()) {
            out.push_back(std::move(r));
        }
    }
    return out;
}

} // namespace w32b
