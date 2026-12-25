#include "w32b/config.h"
#include "w32b/uri.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace w32b {

static std::string trim_ws(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static bool parse_bool(const std::string& v, bool def_val) {
    std::string l = to_lower_ascii(trim_ws(v));
    if (l == "1" || l == "true" || l == "yes" || l == "on") return true;
    if (l == "0" || l == "false" || l == "no" || l == "off") return false;
    return def_val;
}

UserConfig parse_config_ini(const std::string& ini_text) {
    UserConfig cfg;
    std::istringstream iss(ini_text);
    std::string line;
    std::string section;

    while (std::getline(iss, line)) {
        std::string t = trim_ws(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = to_lower_ascii(trim_ws(t.substr(1, t.size() - 2)));
            continue;
        }

        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = to_lower_ascii(trim_ws(t.substr(0, eq)));
        std::string val = trim_ws(t.substr(eq + 1));

        if (section.empty() || section == "general") {
            if (key == "redirect_settings") cfg.redirect_settings = parse_bool(val, true);
            else if (key == "redirect_flyouts") cfg.redirect_flyouts = parse_bool(val, true);
            else if (key == "redirect_inbox_apps") cfg.redirect_inbox_apps = parse_bool(val, true);
            else if (key == "redirect_edge") cfg.redirect_edge = parse_bool(val, true);
            else if (key == "block_bloat_and_risk") cfg.block_bloat_and_risk = parse_bool(val, true);
            else if (key == "log_blocked_uris") cfg.log_blocked_uris = parse_bool(val, false);
            else if (key == "custom_browser") cfg.custom_browser = val;
            else if (key == "theme_mode") cfg.theme_mode = to_lower_ascii(val);
            else if (key == "simple_mode") cfg.simple_mode = parse_bool(val, true);
            else if (key == "preferred_shell_id") cfg.preferred_shell_id = to_lower_ascii(val);
            else if (key == "custom_shell_path") cfg.custom_shell_path = val;
            else if (key == "clipboard_max_items") {
                long n = strtol(val.c_str(), nullptr, 10);
                if (n >= 5 && n <= 500) cfg.clipboard_max_items = static_cast<int>(n);
            }
        } else if (section == "overrides") {
            if (!key.empty() && !val.empty()) {
                cfg.overrides[key] = val;
            }
        }
    }

    return cfg;
}

std::string serialize_config_ini(const UserConfig& cfg) {
    std::ostringstream oss;
    oss << "; Win32Bridge Configuration\n";
    oss << "[General]\n";
    oss << "redirect_settings=" << (cfg.redirect_settings ? "1" : "0") << "\n";
    oss << "redirect_flyouts=" << (cfg.redirect_flyouts ? "1" : "0") << "\n";
    oss << "redirect_inbox_apps=" << (cfg.redirect_inbox_apps ? "1" : "0") << "\n";
    oss << "redirect_edge=" << (cfg.redirect_edge ? "1" : "0") << "\n";
    oss << "block_bloat_and_risk=" << (cfg.block_bloat_and_risk ? "1" : "0") << "\n";
    oss << "log_blocked_uris=" << (cfg.log_blocked_uris ? "1" : "0") << "\n";
    oss << "theme_mode=" << (cfg.theme_mode.empty() ? "auto" : cfg.theme_mode) << "\n";
    oss << "simple_mode=" << (cfg.simple_mode ? "1" : "0") << "\n";
    oss << "clipboard_max_items=" << cfg.clipboard_max_items << "\n";
    if (!cfg.preferred_shell_id.empty()) {
        oss << "preferred_shell_id=" << cfg.preferred_shell_id << "\n";
    }
    if (!cfg.custom_shell_path.empty()) {
        oss << "custom_shell_path=" << cfg.custom_shell_path << "\n";
    }
    if (!cfg.custom_browser.empty()) {
        oss << "custom_browser=" << cfg.custom_browser << "\n";
    }
    oss << "\n[Overrides]\n";
    oss << "; Example: ms-settings:display=control.exe desk.cpl\n";
    oss << "; Example: ms-widgets=block\n";
    oss << "; Example: ms-clock=applet:clock\n";
    for (const auto& kv : cfg.overrides) {
        oss << kv.first << "=" << kv.second << "\n";
    }
    return oss.str();
}

bool load_config_file(const std::string& path, UserConfig& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = parse_config_ini(ss.str());
    return true;
}

bool save_config_file(const std::string& path, const UserConfig& cfg) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    std::string data = serialize_config_ini(cfg);
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    return ofs.good();
}

} // namespace w32b
