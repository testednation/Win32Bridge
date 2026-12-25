#pragma once

#include <string>
#include <unordered_map>

namespace w32b {

struct UserConfig {
    bool redirect_settings = true;
    bool redirect_flyouts = true;
    bool redirect_inbox_apps = true;
    bool redirect_edge = true;
    bool block_bloat_and_risk = true;
    bool log_blocked_uris = false;
    std::string custom_browser;      // optional explicit browser exe for microsoft-edge:
    std::string theme_mode = "auto"; // "auto", "light", "dark", "classic"
    bool simple_mode = true;         // Colorful beginner Simple Mode by default (toggleable to Advanced)
    std::string preferred_shell_id;  // e.g. "openshell", "retrobar", "cairo", "custom"
    std::string custom_shell_path;   // explicit path to any custom shell executable
    int clipboard_max_items = 50;

    // Map of "scheme" or "scheme:target" -> custom action string:
    //   "block"                 -> RouteKind::BlockStub
    //   "applet:<id>"           -> RouteKind::BuiltInApplet
    //   "<command line>"        -> RouteKind::UserCustom (supports %1 for full URI)
    std::unordered_map<std::string, std::string> overrides;
};

// Parse INI text into UserConfig (platform-independent, unit-testable)
UserConfig parse_config_ini(const std::string& ini_text);

// Serialize UserConfig to INI text
std::string serialize_config_ini(const UserConfig& cfg);

// Load/save from filesystem path
bool load_config_file(const std::string& path, UserConfig& out);
inline UserConfig load_config_file(const std::string& path) {
    UserConfig cfg;
    load_config_file(path, cfg);
    return cfg;
}
bool save_config_file(const std::string& path, const UserConfig& cfg);

} // namespace w32b
