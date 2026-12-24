#pragma once

#include <string>
#include <vector>

namespace w32b {

enum class ShellCategory {
    StartMenuAndTaskbar, // Replaces/augments Start Menu or Taskbar inside explorer.exe
    FullShellReplacement // Replaces explorer.exe shell completely
};

struct ShellEntry {
    const char* id;            // Stable key (e.g. "openshell", "retrobar", "cairo", "custom")
    const char* display_name;  // Friendly name
    ShellCategory category;
    const char* process_name;  // Running process name (e.g. "StartMenu.exe")
    const char* probe_path_1;  // Env-expanded path probe 1 (e.g. "%ProgramFiles%\\Open-Shell\\StartMenu.exe")
    const char* probe_path_2;  // Env-expanded path probe 2 (optional fallback)
    const char* config_args;   // Arguments to open shell settings/config (if applicable)
    const char* website;       // Project homepage for user reference
    const char* description;   // Plain-English beginner explanation
};

// Catalog of all supported third-party Windows shells (not just Open-Shell!)
const std::vector<ShellEntry>& known_shells();

const char* shell_category_name(ShellCategory cat);

// Find a known shell entry by ID; returns nullptr if not found
const ShellEntry* find_shell_by_id(const std::string& id);

} // namespace w32b
