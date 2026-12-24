#pragma once

#include "w32b/config.h"
#include <string>
#include <vector>

namespace w32b {

struct ShellTweakState {
    bool classic_context_menu = false;
    bool show_file_extensions = true;
    bool show_hidden_files = false;
    bool disable_lock_screen = false;
    bool disable_recall_ai = false;
    bool disable_bing_start_search = false;
    bool show_clock_seconds = false;
    bool disable_aero_shake = false;
};

struct PortableProfile {
    UserConfig config;
    ShellTweakState tweaks;
    std::vector<std::string> disabled_uwp_ids;
};

// Serialize / parse a single portable .w32b profile bundle (pure C++17, unit-testable)
std::string serialize_portable_profile(const PortableProfile& prof);
PortableProfile parse_portable_profile(const std::string& text);

bool save_portable_profile_file(const std::string& path, const PortableProfile& prof);
bool load_portable_profile_file(const std::string& path, PortableProfile& out);

} // namespace w32b
