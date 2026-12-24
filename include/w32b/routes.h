#pragma once

#include "w32b/uri.h"
#include <string>
#include <vector>

namespace w32b {

enum class RouteKind {
    BuiltInApplet, // Handled by Win32Bridge.exe --applet <action>
    ShellCommand,  // Handled directly by a surviving Win32 CPL/MSC/EXE/CLSID
    EdgeRedirect,  // Rewrite microsoft-edge: -> default browser http(s) URL
    BlockStub,     // Safely neuter telemetry / bloat / security-risk scheme (e.g. ms-msdt:)
    UserCustom     // User-configured command override from win32bridge.ini
};

enum class ProtocolGroup {
    Settings,      // ms-settings:
    ShellFlyouts,  // ms-availablenetworks:, ms-actioncenter:, ms-projection:, ms-screenclip:, ms-inputapp:
    InboxApps,     // ms-windows-defender:, ms-clock:, ms-windows-store:, ms-photos:, search-ms:, etc.
    EdgeRedirect,  // microsoft-edge:
    BloatAndRisk   // ms-msdt:, ms-getstarted:, ms-feedback-hub:, ms-contact-support:, ms-widgets:, ms-copilot:
};

struct RouteEntry {
    const char* scheme;       // lowercase scheme without ':' (e.g. "ms-settings")
    const char* target;       // lowercase target or "*" for scheme wildcard (e.g. "network-wifi")
    RouteKind kind;
    ProtocolGroup group;
    const char* action;       // applet id (e.g. "wifi") or shell command (e.g. "control.exe ncpa.cpl")
    const char* category;     // UI category label
    const char* description;  // Human-readable description
};

struct ResolvedRoute {
    RouteKind kind = RouteKind::BuiltInApplet;
    ProtocolGroup group = ProtocolGroup::Settings;
    std::string scheme;
    std::string target;
    std::string action;
    std::string category;
    std::string description;
    bool matched = false;
    bool from_user_config = false;
};

struct UserConfig;

// Returns the full static catalog of all built-in ms-* routes (170+ entries).
const std::vector<RouteEntry>& builtin_routes();

// Returns deduplicated list of all protocol schemes managed by Win32Bridge.
struct ManagedScheme {
    std::string scheme;
    ProtocolGroup group;
    std::string description;
};
std::vector<ManagedScheme> managed_schemes();

// Resolve a parsed URI against optional user config overrides + built-in routing table.
ResolvedRoute resolve_route(const ParsedUri& uri, const UserConfig* config = nullptr);

const char* route_kind_name(RouteKind kind);
const char* protocol_group_name(ProtocolGroup group);

} // namespace w32b
