#include "w32b/routes.h"
#include "w32b/config.h"

#include <unordered_set>

namespace w32b {

const char* route_kind_name(RouteKind kind) {
    switch (kind) {
        case RouteKind::BuiltInApplet: return "Win32 Applet";
        case RouteKind::ShellCommand:  return "Win32 CPL/EXE";
        case RouteKind::EdgeRedirect:  return "Browser Redirect";
        case RouteKind::BlockStub:     return "Blocked (Stub)";
        case RouteKind::UserCustom:    return "User Override";
    }
    return "Unknown";
}

const char* protocol_group_name(ProtocolGroup group) {
    switch (group) {
        case ProtocolGroup::Settings:     return "Settings";
        case ProtocolGroup::ShellFlyouts: return "Shell Flyouts";
        case ProtocolGroup::InboxApps:    return "Inbox Apps";
        case ProtocolGroup::EdgeRedirect: return "Edge Redirect";
        case ProtocolGroup::BloatAndRisk: return "Bloat & Risk";
    }
    return "Other";
}

const std::vector<RouteEntry>& builtin_routes() {
    static const std::vector<RouteEntry> kRoutes = {
        // =====================================================================
        // 1. ms-settings: — System
        // =====================================================================
        {"ms-settings", "",                        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "hub",     "System", "Win32Bridge Control Center"},
        {"ms-settings", "system",                  RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe sysdm.cpl", "System", "System Properties"},
        {"ms-settings", "about",                   RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe sysdm.cpl", "System", "System Properties / About"},
        {"ms-settings", "display",                 RouteKind::BuiltInApplet, ProtocolGroup::Settings, "display", "System", "Display, Refresh Rate & HDR"},
        {"ms-settings", "display-advanced",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "display", "System", "Advanced Display Settings"},
        {"ms-settings", "display-advancedgraphics",RouteKind::BuiltInApplet, ProtocolGroup::Settings, "display", "System", "Graphics & Display Settings"},
        {"ms-settings", "nightlight",              RouteKind::BuiltInApplet, ProtocolGroup::Settings, "display", "System", "Night Light / Color Gamma"},
        {"ms-settings", "screenrotation",          RouteKind::BuiltInApplet, ProtocolGroup::Settings, "display", "System", "Display Orientation"},
        {"ms-settings", "project",                 RouteKind::BuiltInApplet, ProtocolGroup::Settings, "flyout-project", "System", "Projecting to Display"},
        {"ms-settings", "sound",                   RouteKind::BuiltInApplet, ProtocolGroup::Settings, "sound",   "System", "WASAPI Sound & Device Mixer"},
        {"ms-settings", "sound-devices",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe mmsys.cpl", "System", "Classic Sound Devices"},
        {"ms-settings", "apps-volume",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "sound",   "System", "Per-App Volume Mixer (WASAPI)"},
        {"ms-settings", "notifications",           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "flyout-controls", "System", "Notifications & Quick Controls"},
        {"ms-settings", "quiethours",              RouteKind::BuiltInApplet, ProtocolGroup::Settings, "flyout-controls", "System", "Focus Assist / Quiet Hours"},
        {"ms-settings", "quietmomentshome",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "flyout-controls", "System", "Focus Assist"},
        {"ms-settings", "powersleep",              RouteKind::BuiltInApplet, ProtocolGroup::Settings, "power",     "System", "Power Plans, Boost & Drive Health"},
        {"ms-settings", "batterysaver",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "power",     "System", "Battery & Power Plan Switcher"},
        {"ms-settings", "batterysaver-settings",   RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe powercfg.cpl", "System", "Battery Saver Settings"},
        {"ms-settings", "batterysaver-usagedetails",RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe powercfg.cpl", "System", "Power Plan Settings"},
        {"ms-settings", "storagesense",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "diskspace", "System", "Classic Disk Space Analyzer"},
        {"ms-settings", "storagepolicies",         RouteKind::BuiltInApplet, ProtocolGroup::Settings, "diskspace", "System", "Disk Space & Storage Cleaner"},
        {"ms-settings", "savelocations",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "diskmgmt.msc", "System", "Disk Management"},
        {"ms-settings", "disksandvolumes",         RouteKind::ShellCommand,  ProtocolGroup::Settings, "diskmgmt.msc", "System", "Disks & Volumes"},
        {"ms-settings", "multitasking",            RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe sysdm.cpl,,3", "System", "Performance & Multitasking"},
        {"ms-settings", "activation",              RouteKind::ShellCommand,  ProtocolGroup::Settings, "slui.exe", "System", "Windows Activation"},
        {"ms-settings", "troubleshoot",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "rescue",    "System", "Windows Rescue & Cache Cleaner"},
        {"ms-settings", "recovery",                RouteKind::BuiltInApplet, ProtocolGroup::Settings, "snapshots", "System", "Snapshots, Rollback & System Restore"},
        {"ms-settings", "remotedesktop",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe sysdm.cpl,,5", "System", "Remote Desktop Properties"},
        {"ms-settings", "clipboard",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "clipboard", "System", "Native Win32 Clipboard History"},
        {"ms-settings", "crossdevice",             RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe sysdm.cpl,,5", "System", "Shared Experiences"},
        {"ms-settings", "tabletmode",              RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe desk.cpl", "System", "Tablet / Desktop Settings"},
        {"ms-settings", "deviceencryption",        RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe /name Microsoft.BitLockerDriveEncryption", "System", "BitLocker Encryption"},

        // =====================================================================
        // 2. ms-settings: — Network & Internet
        // =====================================================================
        {"ms-settings", "network",                 RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Wi-Fi & Network Manager"},
        {"ms-settings", "network-status",          RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Network Status & Adapters"},
        {"ms-settings", "network-wifi",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Wi-Fi Networks (WLANAPI)"},
        {"ms-settings", "network-wifisettings",    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Manage Known Wi-Fi"},
        {"ms-settings", "network-ethernet",        RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe ncpa.cpl", "Network", "Network Connections (ncpa.cpl)"},
        {"ms-settings", "network-dialup",          RouteKind::ShellCommand,  ProtocolGroup::Settings, "rasphone.exe", "Network", "Dial-up Connections"},
        {"ms-settings", "network-vpn",             RouteKind::ShellCommand,  ProtocolGroup::Settings, "rasphone.exe", "Network", "VPN Connections"},
        {"ms-settings", "network-airplanemode",    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Wireless & Airplane Mode"},
        {"ms-settings", "network-mobilehotspot",   RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe ncpa.cpl", "Network", "Network Adapters / Hotspot"},
        {"ms-settings", "network-proxy",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe inetcpl.cpl,,4", "Network", "Internet Proxy Settings"},
        {"ms-settings", "network-cellular",        RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe ncpa.cpl", "Network", "Cellular / Network Connections"},
        {"ms-settings", "network-directaccess",    RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe ncpa.cpl", "Network", "DirectAccess / Connections"},
        {"ms-settings", "network-wificalling",     RouteKind::BuiltInApplet, ProtocolGroup::Settings, "wifi", "Network", "Wi-Fi Calling"},
        {"ms-settings", "datausage",               RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe ncpa.cpl", "Network", "Network Usage & Connections"},

        // =====================================================================
        // 3. ms-settings: — Devices & Bluetooth
        // =====================================================================
        {"ms-settings", "devices",                 RouteKind::BuiltInApplet, ProtocolGroup::Settings, "bluetooth", "Devices", "Bluetooth & Devices"},
        {"ms-settings", "bluetooth",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "bluetooth", "Devices", "Bluetooth Manager"},
        {"ms-settings", "connecteddevices",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "bluetooth", "Devices", "Connected Devices"},
        {"ms-settings", "printers",                RouteKind::ShellCommand,  ProtocolGroup::Settings, "explorer.exe shell:::{A8A91A66-3A7D-4424-8D24-04E180695C7A}", "Devices", "Devices and Printers"},
        {"ms-settings", "mousetouchpad",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe main.cpl", "Devices", "Mouse Properties"},
        {"ms-settings", "devices-touchpad",        RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe main.cpl", "Devices", "Mouse & Touchpad Properties"},
        {"ms-settings", "devices-touch",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe tabletpc.cpl", "Devices", "Tablet PC Settings"},
        {"ms-settings", "typing",                  RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe main.cpl @1", "Devices", "Keyboard Properties"},
        {"ms-settings", "pen",                     RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe tabletpc.cpl", "Devices", "Pen & Touch Settings"},
        {"ms-settings", "autoplay",                RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe /name Microsoft.AutoPlay", "Devices", "AutoPlay Control Panel"},
        {"ms-settings", "usb",                     RouteKind::ShellCommand,  ProtocolGroup::Settings, "devmgmt.msc", "Devices", "Device Manager (USB)"},
        {"ms-settings", "camera",                  RouteKind::ShellCommand,  ProtocolGroup::Settings, "devmgmt.msc", "Devices", "Camera Devices"},
        {"ms-settings", "wheel",                   RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe joy.cpl", "Devices", "Game Controllers / Wheel"},

        // =====================================================================
        // 4. ms-settings: — Apps & Features
        // =====================================================================
        {"ms-settings", "appsfeatures",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "apps", "Apps", "Installed Apps & Uninstaller"},
        {"ms-settings", "appsfeatures-app",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "apps", "Apps", "App Features & Uninstall"},
        {"ms-settings", "defaultapps",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "defaultapps", "Apps", "Default Apps & File Associations"},
        {"ms-settings", "startupapps",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "apps", "Apps", "Startup Programs Manager"},
        {"ms-settings", "optionalfeatures",        RouteKind::ShellCommand,  ProtocolGroup::Settings, "optionalfeatures.exe", "Apps", "Windows Features"},
        {"ms-settings", "appsforwebsites",         RouteKind::BuiltInApplet, ProtocolGroup::Settings, "apps", "Apps", "Apps for Websites"},
        {"ms-settings", "videoplayback",           RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe mmsys.cpl", "Apps", "Multimedia Settings"},
        {"ms-settings", "maps",                    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "apps", "Apps", "Offline Maps / Apps"},

        // =====================================================================
        // 5. ms-settings: — Personalization
        // =====================================================================
        {"ms-settings", "personalization",            RouteKind::ShellCommand, ProtocolGroup::Settings, "explorer.exe shell:::{ED834ED6-4B5A-4bfe-8F11-A626DCB6A921}", "Personalization", "Classic Personalization"},
        {"ms-settings", "personalization-background", RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.Personalization /page pageWallpaper", "Personalization", "Desktop Background"},
        {"ms-settings", "colors",                     RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.Personalization /page pageColorization", "Personalization", "Window Colors"},
        {"ms-settings", "personalization-colors",     RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.Personalization /page pageColorization", "Personalization", "Colors"},
        {"ms-settings", "lockscreen",                 RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe desk.cpl,,1", "Personalization", "Screen Saver & Lock"},
        {"ms-settings", "themes",                     RouteKind::ShellCommand, ProtocolGroup::Settings, "explorer.exe shell:::{ED834ED6-4B5A-4bfe-8F11-A626DCB6A921}", "Personalization", "Classic Themes"},
        {"ms-settings", "fonts",                      RouteKind::ShellCommand, ProtocolGroup::Settings, "explorer.exe shell:Fonts", "Personalization", "Fonts Folder"},
        {"ms-settings", "personalization-start",      RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.Taskbar", "Personalization", "Start & Taskbar"},
        {"ms-settings", "taskbar",                    RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.Taskbar", "Personalization", "Taskbar Properties"},
        {"ms-settings", "personalization-textinput",  RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe main.cpl @1", "Personalization", "Text Input"},

        // =====================================================================
        // 6. ms-settings: — Accounts
        // =====================================================================
        {"ms-settings", "accounts",                RouteKind::BuiltInApplet, ProtocolGroup::Settings, "accounts", "Accounts", "Classic Local User Accounts & Auto-Login"},
        {"ms-settings", "yourinfo",                RouteKind::BuiltInApplet, ProtocolGroup::Settings, "accounts", "Accounts", "Local User Accounts Manager"},
        {"ms-settings", "emailandaccounts",        RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.CredentialManager", "Accounts", "Credential Manager"},
        {"ms-settings", "signinoptions",           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "accounts", "Accounts", "Sign-in, Passwords & Auto-Login"},
        {"ms-settings", "workplace",               RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe sysdm.cpl,,1", "Accounts", "Domain / Workgroup Join"},
        {"ms-settings", "otherusers",              RouteKind::BuiltInApplet, ProtocolGroup::Settings, "accounts", "Accounts", "Local Users Manager (Works on Home)"},
        {"ms-settings", "family-group",            RouteKind::ShellCommand, ProtocolGroup::Settings, "netplwiz.exe", "Accounts", "Family / Local Users"},
        {"ms-settings", "sync",                    RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.SyncCenter", "Accounts", "Sync Center"},
        {"ms-settings", "assignedaccess",          RouteKind::ShellCommand, ProtocolGroup::Settings, "lusrmgr.msc", "Accounts", "Kiosk / User Accounts"},

        // =====================================================================
        // 7. ms-settings: — Time & Language
        // =====================================================================
        {"ms-settings", "dateandtime",             RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe timedate.cpl", "Time & Language", "Date and Time"},
        {"ms-settings", "regionformatting",        RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe intl.cpl", "Time & Language", "Region & Formats"},
        {"ms-settings", "regionlanguage",          RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe intl.cpl", "Time & Language", "Region and Language"},
        {"ms-settings", "regionlanguage-jpnime",   RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe intl.cpl", "Time & Language", "IME / Language Settings"},
        {"ms-settings", "speech",                  RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe /name Microsoft.SpeechRecognition", "Time & Language", "Speech Recognition"},

        // =====================================================================
        // 8. ms-settings: — Privacy & Security
        // =====================================================================
        {"ms-settings", "privacy",                      RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Privacy & ConsentStore Manager"},
        {"ms-settings", "privacy-general",              RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "General Privacy & Ad ID"},
        {"ms-settings", "privacy-speech",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Speech Privacy"},
        {"ms-settings", "privacy-speechtyping",         RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Inking & Typing Privacy"},
        {"ms-settings", "privacy-feedback",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Diagnostics & Telemetry"},
        {"ms-settings", "privacy-activityhistory",      RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Activity History"},
        {"ms-settings", "privacy-location",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Location Permissions"},
        {"ms-settings", "privacy-webcam",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Camera Permissions"},
        {"ms-settings", "privacy-microphone",           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Microphone Permissions"},
        {"ms-settings", "privacy-voiceactivation",      RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Voice Activation"},
        {"ms-settings", "privacy-notifications",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Notification Access"},
        {"ms-settings", "privacy-accountinfo",          RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Account Info Access"},
        {"ms-settings", "privacy-contacts",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Contacts Access"},
        {"ms-settings", "privacy-calendar",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Calendar Access"},
        {"ms-settings", "privacy-phonecalls",           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Phone Calls Access"},
        {"ms-settings", "privacy-callhistory",          RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Call History Access"},
        {"ms-settings", "privacy-email",                RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Email Access"},
        {"ms-settings", "privacy-tasks",                RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Tasks Access"},
        {"ms-settings", "privacy-messaging",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Messaging Access"},
        {"ms-settings", "privacy-radios",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Radio Control Access"},
        {"ms-settings", "privacy-customdevices",        RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Other Devices Access"},
        {"ms-settings", "privacy-backgroundapps",       RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Background Apps"},
        {"ms-settings", "privacy-appdiagnostics",       RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "App Diagnostics"},
        {"ms-settings", "privacy-documents",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Documents Access"},
        {"ms-settings", "privacy-pictures",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Pictures Access"},
        {"ms-settings", "privacy-videos",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "Videos Access"},
        {"ms-settings", "privacy-broadfilesystemaccess",RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy", "Privacy", "File System Access"},

        // =====================================================================
        // 9. ms-settings: — Update & Security
        // =====================================================================
        {"ms-settings", "windowsupdate",            RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Windows Update (Classic WUA)"},
        {"ms-settings", "windowsupdate-action",     RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Check for Updates (WUA)"},
        {"ms-settings", "windowsupdate-history",    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Update History (WUA)"},
        {"ms-settings", "windowsupdate-options",    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Update Options (WUA)"},
        {"ms-settings", "windowsupdate-activehours",RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Active Hours / WU"},
        {"ms-settings", "windowsupdate-restartoptions",RouteKind::BuiltInApplet,ProtocolGroup::Settings,"update",  "Update & Security", "Restart Options / WU"},
        {"ms-settings", "delivery-optimization",    RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Delivery Optimization"},
        {"ms-settings", "windowsdefender",          RouteKind::BuiltInApplet, ProtocolGroup::Settings, "defender", "Update & Security", "Windows Defender (WMI)"},
        {"ms-settings", "backup",                   RouteKind::ShellCommand,  ProtocolGroup::Settings, "control.exe /name Microsoft.BackupAndRestoreCenter", "Update & Security", "Backup and Restore (Win7)"},
        {"ms-settings", "findmydevice",             RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy",  "Update & Security", "Location / Find My Device"},
        {"ms-settings", "developers",               RouteKind::BuiltInApplet, ProtocolGroup::Settings, "privacy",  "Update & Security", "Developer / Privacy Settings"},
        {"ms-settings", "windowsinsider",           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "update",   "Update & Security", "Windows Update / Insider"},

        // =====================================================================
        // 10. ms-settings: — Ease of Access / Accessibility & Gaming / Search
        // =====================================================================
        {"ms-settings", "easeofaccess",                RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe access.cpl", "Accessibility", "Ease of Access Center"},
        {"ms-settings", "easeofaccess-display",        RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe access.cpl", "Accessibility", "Ease of Access Display"},
        {"ms-settings", "easeofaccess-cursorandpointersize",RouteKind::ShellCommand,ProtocolGroup::Settings,"control.exe main.cpl,,1", "Accessibility", "Mouse Pointers"},
        {"ms-settings", "easeofaccess-magnifier",      RouteKind::ShellCommand, ProtocolGroup::Settings, "magnify.exe", "Accessibility", "Magnifier"},
        {"ms-settings", "easeofaccess-colorfilter",    RouteKind::BuiltInApplet,ProtocolGroup::Settings, "display", "Accessibility", "Color Filter / Display"},
        {"ms-settings", "easeofaccess-highcontrast",   RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe access.cpl", "Accessibility", "High Contrast"},
        {"ms-settings", "easeofaccess-narrator",       RouteKind::ShellCommand, ProtocolGroup::Settings, "narrator.exe", "Accessibility", "Narrator"},
        {"ms-settings", "easeofaccess-audio",          RouteKind::BuiltInApplet,ProtocolGroup::Settings, "sound", "Accessibility", "Audio Accessibility"},
        {"ms-settings", "easeofaccess-closedcaptioning",RouteKind::ShellCommand,ProtocolGroup::Settings, "control.exe access.cpl", "Accessibility", "Closed Captions"},
        {"ms-settings", "easeofaccess-keyboard",       RouteKind::ShellCommand, ProtocolGroup::Settings, "osk.exe", "Accessibility", "On-Screen Keyboard"},
        {"ms-settings", "easeofaccess-mouse",          RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe main.cpl", "Accessibility", "Mouse Keys"},
        {"ms-settings", "gaming-gamebar",              RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe joy.cpl", "Gaming", "Game Controllers"},
        {"ms-settings", "gaming-gamedvr",              RouteKind::BuiltInApplet,ProtocolGroup::Settings, "flyout-clip", "Gaming", "Screen Capture"},
        {"ms-settings", "gaming-gamemode",             RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe powercfg.cpl", "Gaming", "High Performance Power Plan"},
        {"ms-settings", "gaming-xboxnetworking",       RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe ncpa.cpl", "Gaming", "Network Connections"},
        {"ms-settings", "search",                      RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe srchadmin.dll", "Search", "Indexing Options"},
        {"ms-settings", "search-permissions",          RouteKind::BuiltInApplet,ProtocolGroup::Settings, "privacy", "Search", "Search Permissions"},
        {"ms-settings", "search-moredetails",          RouteKind::ShellCommand, ProtocolGroup::Settings, "control.exe srchadmin.dll", "Search", "Windows Search Indexing"},
        {"ms-settings", "cortana",                     RouteKind::BuiltInApplet,ProtocolGroup::Settings, "privacy", "Search", "Search & Privacy"},

        // Fallback wildcard for any unrecognized ms-settings: subpage
        {"ms-settings", "*",                           RouteKind::BuiltInApplet, ProtocolGroup::Settings, "hub", "System", "Win32Bridge Control Center (Fallback)"},

        // =====================================================================
        // 11. Shell Flyouts & Input Experience Protocols
        // =====================================================================
        {"ms-availablenetworks", "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-net",      "Shell Flyouts", "Native Win32 Wi-Fi / Network Flyout"},
        {"ms-actioncenter",      "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-controls", "Shell Flyouts", "Native Win32 Quick Controls & Action Center"},
        {"ms-controlcenter",     "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-controls", "Shell Flyouts", "Native Win32 Quick Settings Flyout"},
        {"ms-projection",        "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-project",  "Shell Flyouts", "Native Win32 Display Projection Switcher"},
        {"ms-settings-connectabledevices", "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-project", "Shell Flyouts", "Connectable Displays / Projection"},
        {"ms-screenclip",        "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-clip",     "Shell Flyouts", "Native Win32 Region Screenshot Clipper"},
        {"ms-screensketch",      "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-clip",     "Shell Flyouts", "Native Win32 Screen Capture"},
        {"ms-inputapp",          "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-emoji",    "Shell Flyouts", "Native Win32 Emoji & Unicode Picker"},
        {"ms-virtualtouchpad",   "*", RouteKind::ShellCommand,  ProtocolGroup::ShellFlyouts, "osk.exe",         "Shell Flyouts", "Classic On-Screen Keyboard"},
        {"ms-penworkspace",      "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-clip",     "Shell Flyouts", "Screen Clip / Pen Workspace"},
        {"ms-gamingoverlay",     "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "flyout-clip",     "Shell Flyouts", "Screen Capture Overlay"},
        {"ms-taskswitcher",      "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "desktops",        "Shell Flyouts", "Native Win32 Virtual Desktop & Window Switcher"},
        {"ms-search",            "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "search",          "Shell Flyouts", "Native Win32 Local File Search"},
        {"ms-windows-search",    "*", RouteKind::BuiltInApplet, ProtocolGroup::ShellFlyouts, "search",          "Shell Flyouts", "Native Win32 Local File Search"},

        // =====================================================================
        // 12. Inbox Modern / UWP App Replacements
        // =====================================================================
        {"ms-windows-defender",     "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "defender", "Inbox Apps", "Native Win32 Defender Dashboard (WMI)"},
        {"windowsdefender",         "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "defender", "Inbox Apps", "Native Win32 Defender Dashboard (WMI)"},
        {"ms-clock",                "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "clock",    "Inbox Apps", "Native Win32 Clock, Timer & Stopwatch"},
        {"ms-windows-store",        "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "store",    "Inbox Apps", "Native Win32 Package Manager (winget/scoop)"},
        {"ms-photos",               "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "photos",   "Inbox Apps", "Native Win32 WIC Photo Viewer"},
        {"search-ms",               "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "search",   "Inbox Apps", "Safe Native Win32 Local File Search"},
        {"ms-calculator",           "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "calc.exe", "Inbox Apps", "Classic Calculator"},
        {"calculator",              "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "calc.exe", "Inbox Apps", "Classic Calculator"},
        {"ms-paint",                "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "mspaint.exe", "Inbox Apps", "Classic Paint"},
        {"ms-printqueue",           "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "explorer.exe shell:::{A8A91A66-3A7D-4424-8D24-04E180695C7A}", "Inbox Apps", "Classic Print Queue / Printers"},
        {"ms-quick-assist",         "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "msra.exe", "Inbox Apps", "Classic Remote Assistance"},
        {"ms-media-player",         "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "wmplayer.exe", "Inbox Apps", "Windows Media Player Legacy"},
        {"mswindowsmusic",          "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "wmplayer.exe", "Inbox Apps", "Windows Media Player Legacy"},
        {"mswindowsvideo",          "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "wmplayer.exe", "Inbox Apps", "Windows Media Player Legacy"},
        {"ms-soundrecorder",        "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "recorder", "Inbox Apps", "Native Win32 WAV Sound Recorder (waveIn)"},
        {"ms-camera",               "*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "camera",   "Inbox Apps", "Native Win32 Webcam Snapshot (AVICap32)"},
        {"microsoft.windows.camera","*", RouteKind::BuiltInApplet, ProtocolGroup::InboxApps, "camera",   "Inbox Apps", "Native Win32 Webcam Snapshot (AVICap32)"},
        {"ms-people",               "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "wab.exe",  "Inbox Apps", "Windows Contacts"},
        {"ms-wordpad",              "*", RouteKind::ShellCommand,  ProtocolGroup::InboxApps, "write.exe","Inbox Apps", "WordPad / Write"},

        // =====================================================================
        // 13. Forced Edge Browser Redirect
        // =====================================================================
        {"microsoft-edge",          "*", RouteKind::EdgeRedirect,  ProtocolGroup::EdgeRedirect, "default-browser", "Edge Redirect", "Rewrite microsoft-edge: to default Win32 browser"},

        // =====================================================================
        // 14. Bloat, Telemetry & High-Risk Schemes (Safely Blocked / Stubbed)
        // =====================================================================
        {"ms-msdt",                 "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Security", "Block MSDT (Follina CVE-2022-30190 vector)"},
        {"ms-getstarted",           "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Get Started / Tips nag"},
        {"ms-contact-support",      "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Contact Support UWP"},
        {"ms-feedback-hub",         "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Feedback Hub telemetry"},
        {"feedback-hub",            "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Feedback Hub telemetry"},
        {"ms-widgets",              "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block WebView2 Widgets Board"},
        {"ms-copilot",              "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Copilot sidebar"},
        {"ms-cxh",                  "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Cloud Experience Host nag"},
        {"ms-cortana",              "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat",    "Block Cortana"},
        {"ms-retaildemo-launchbioenrollment", "*", RouteKind::BlockStub, ProtocolGroup::BloatAndRisk, "block", "Bloat", "Block Retail Demo"},
    };
    return kRoutes;
}

std::vector<ManagedScheme> managed_schemes() {
    std::vector<ManagedScheme> out;
    std::unordered_set<std::string> seen;
    for (const auto& r : builtin_routes()) {
        std::string s = r.scheme;
        if (seen.insert(s).second) {
            ManagedScheme ms;
            ms.scheme = s;
            ms.group = r.group;
            if (s == "ms-settings") {
                ms.description = "Windows Settings (120+ pages routed to Win32 CPLs & native applets)";
            } else {
                ms.description = r.description;
            }
            out.push_back(std::move(ms));
        }
    }
    return out;
}

static bool apply_override_value(const std::string& val, ResolvedRoute& out) {
    std::string low = to_lower_ascii(val);
    out.matched = true;
    out.from_user_config = true;
    out.category = "User Override";
    if (low == "block" || low == "noop" || low == "none") {
        out.kind = RouteKind::BlockStub;
        out.action = "block";
        out.description = "Blocked by win32bridge.ini";
        return true;
    }
    const std::string applet_prefix = "applet:";
    if (low.rfind(applet_prefix, 0) == 0) {
        out.kind = RouteKind::BuiltInApplet;
        out.action = val.substr(applet_prefix.size());
        out.description = "Applet override from win32bridge.ini";
        return true;
    }
    out.kind = RouteKind::UserCustom;
    out.action = val;
    out.description = "Custom command from win32bridge.ini";
    return true;
}

ResolvedRoute resolve_route(const ParsedUri& uri, const UserConfig* config) {
    ResolvedRoute res;
    if (!uri.valid) return res;

    res.scheme = uri.scheme;
    res.target = uri.target;

    // 1. Check exact user override: "scheme:target" then wildcard "scheme"
    if (config != nullptr) {
        std::string exact_key = uri.scheme + ":" + uri.target;
        auto it = config->overrides.find(exact_key);
        if (it != config->overrides.end()) {
            apply_override_value(it->second, res);
            return res;
        }
        auto it_scheme = config->overrides.find(uri.scheme);
        if (it_scheme != config->overrides.end()) {
            apply_override_value(it_scheme->second, res);
            return res;
        }
    }

    // 2. Match built-in table: exact (scheme + target) first, then prefix, then wildcard "*"
    const auto& routes = builtin_routes();
    const RouteEntry* wildcard_match = nullptr;
    const RouteEntry* prefix_match = nullptr;
    size_t best_prefix_len = 0;

    for (const auto& r : routes) {
        if (uri.scheme != r.scheme) continue;

        std::string rt = r.target;
        if (rt == uri.target) {
            res.kind = r.kind;
            res.group = r.group;
            res.action = r.action;
            res.category = r.category;
            res.description = r.description;
            res.matched = true;
            return res;
        }
        if (rt == "*") {
            wildcard_match = &r;
        } else if (!rt.empty() && uri.target.size() > rt.size() &&
                   uri.target.rfind(rt, 0) == 0 &&
                   (uri.target[rt.size()] == '-' || uri.target[rt.size()] == '/')) {
            if (rt.size() > best_prefix_len) {
                best_prefix_len = rt.size();
                prefix_match = &r;
            }
        }
    }

    const RouteEntry* chosen = prefix_match ? prefix_match : wildcard_match;
    if (chosen) {
        res.kind = chosen->kind;
        res.group = chosen->group;
        res.action = chosen->action;
        res.category = chosen->category;
        res.description = chosen->description;
        res.matched = true;
    }
    return res;
}

} // namespace w32b
