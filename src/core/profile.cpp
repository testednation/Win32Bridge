#include "w32b/profile.h"
#include "w32b/uri.h"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace w32b {

static std::string trim_s(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static bool to_bool(const std::string& v, bool def_v) {
    std::string l = to_lower_ascii(trim_s(v));
    if (l == "1" || l == "true" || l == "yes") return true;
    if (l == "0" || l == "false" || l == "no") return false;
    return def_v;
}

std::string serialize_portable_profile(const PortableProfile& prof) {
    std::ostringstream oss;
    oss << "; Win32Bridge Portable Profile Bundle (.w32b v2)\n";
    oss << serialize_config_ini(prof.config) << "\n";
    oss << "[Tweaks]\n";
    oss << "classic_context_menu=" << (prof.tweaks.classic_context_menu ? "1" : "0") << "\n";
    oss << "show_file_extensions=" << (prof.tweaks.show_file_extensions ? "1" : "0") << "\n";
    oss << "show_hidden_files=" << (prof.tweaks.show_hidden_files ? "1" : "0") << "\n";
    oss << "disable_lock_screen=" << (prof.tweaks.disable_lock_screen ? "1" : "0") << "\n";
    oss << "disable_recall_ai=" << (prof.tweaks.disable_recall_ai ? "1" : "0") << "\n";
    oss << "disable_bing_start_search=" << (prof.tweaks.disable_bing_start_search ? "1" : "0") << "\n";
    oss << "show_clock_seconds=" << (prof.tweaks.show_clock_seconds ? "1" : "0") << "\n";
    oss << "disable_aero_shake=" << (prof.tweaks.disable_aero_shake ? "1" : "0") << "\n";
    oss << "disable_ucpd_driver=" << (prof.tweaks.disable_ucpd_driver ? "1" : "0") << "\n";
    oss << "fix_win11_smb_sharing=" << (prof.tweaks.fix_win11_smb_sharing ? "1" : "0") << "\n";
    oss << "disable_open_file_warning=" << (prof.tweaks.disable_open_file_warning ? "1" : "0") << "\n";
    oss << "disable_win11_ads_tips=" << (prof.tweaks.disable_win11_ads_tips ? "1" : "0") << "\n";
    oss << "disable_telemetry_nags=" << (prof.tweaks.disable_telemetry_nags ? "1" : "0") << "\n";
    oss << "disable_smartscreen_nag=" << (prof.tweaks.disable_smartscreen_nag ? "1" : "0") << "\n";
    oss << "disable_wu_driver_updates=" << (prof.tweaks.disable_wu_driver_updates ? "1" : "0") << "\n";
    oss << "disable_fast_startup=" << (prof.tweaks.disable_fast_startup ? "1" : "0") << "\n";
    oss << "io_disable_last_access=" << (prof.tweaks.io_disable_last_access ? "1" : "0") << "\n";
    oss << "io_disable_8dot3=" << (prof.tweaks.io_disable_8dot3 ? "1" : "0") << "\n";
    oss << "io_ntfs_mem_usage=" << (prof.tweaks.io_ntfs_mem_usage ? "1" : "0") << "\n";
    oss << "io_long_paths=" << (prof.tweaks.io_long_paths ? "1" : "0") << "\n";
    oss << "io_disable_wsearch=" << (prof.tweaks.io_disable_wsearch ? "1" : "0") << "\n";
    oss << "io_disable_sysmain=" << (prof.tweaks.io_disable_sysmain ? "1" : "0") << "\n";
    oss << "io_disable_net_throttle=" << (prof.tweaks.io_disable_net_throttle ? "1" : "0") << "\n";
    oss << "io_disable_paging_exec=" << (prof.tweaks.io_disable_paging_exec ? "1" : "0") << "\n";
    oss << "perf_disable_mpo=" << (prof.tweaks.perf_disable_mpo ? "1" : "0") << "\n";
    oss << "perf_disable_gamedvr=" << (prof.tweaks.perf_disable_gamedvr ? "1" : "0") << "\n";
    oss << "perf_disable_mouse_accel=" << (prof.tweaks.perf_disable_mouse_accel ? "1" : "0") << "\n";
    oss << "perf_enable_hags=" << (prof.tweaks.perf_enable_hags ? "1" : "0") << "\n";
    oss << "perf_disable_nagle=" << (prof.tweaks.perf_disable_nagle ? "1" : "0") << "\n";
    oss << "perf_priority_sep=" << prof.tweaks.perf_priority_sep << "\n";
    oss << "wu_block_auto_reboot=" << (prof.tweaks.wu_block_auto_reboot ? "1" : "0") << "\n";
    oss << "wu_target_version=" << prof.tweaks.wu_target_version << "\n";
    oss << "ctx_open_cmd_here=" << (prof.tweaks.ctx_open_cmd_here ? "1" : "0") << "\n";
    oss << "ctx_copy_full_path=" << (prof.tweaks.ctx_copy_full_path ? "1" : "0") << "\n";
    oss << "ctx_sha256_hash=" << (prof.tweaks.ctx_sha256_hash ? "1" : "0") << "\n";
    oss << "ctx_take_ownership=" << (prof.tweaks.ctx_take_ownership ? "1" : "0") << "\n";
    oss << "\n[UwpDisabled]\n";
    for (const auto& id : prof.disabled_uwp_ids) {
        if (!id.empty()) oss << id << "=1\n";
    }
    return oss.str();
}

PortableProfile parse_portable_profile(const std::string& text) {
    PortableProfile prof;
    prof.config = parse_config_ini(text);

    std::istringstream iss(text);
    std::string line, section;
    while (std::getline(iss, line)) {
        std::string t = trim_s(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = to_lower_ascii(trim_s(t.substr(1, t.size() - 2)));
            continue;
        }
        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string k = to_lower_ascii(trim_s(t.substr(0, eq)));
        std::string v = trim_s(t.substr(eq + 1));

        if (section == "tweaks") {
            if (k == "classic_context_menu") prof.tweaks.classic_context_menu = to_bool(v, false);
            else if (k == "show_file_extensions") prof.tweaks.show_file_extensions = to_bool(v, true);
            else if (k == "show_hidden_files") prof.tweaks.show_hidden_files = to_bool(v, false);
            else if (k == "disable_lock_screen") prof.tweaks.disable_lock_screen = to_bool(v, false);
            else if (k == "disable_recall_ai") prof.tweaks.disable_recall_ai = to_bool(v, false);
            else if (k == "disable_bing_start_search") prof.tweaks.disable_bing_start_search = to_bool(v, false);
            else if (k == "show_clock_seconds") prof.tweaks.show_clock_seconds = to_bool(v, false);
            else if (k == "disable_aero_shake") prof.tweaks.disable_aero_shake = to_bool(v, false);
            else if (k == "disable_ucpd_driver") prof.tweaks.disable_ucpd_driver = to_bool(v, false);
            else if (k == "fix_win11_smb_sharing") prof.tweaks.fix_win11_smb_sharing = to_bool(v, false);
            else if (k == "disable_open_file_warning") prof.tweaks.disable_open_file_warning = to_bool(v, false);
            else if (k == "disable_win11_ads_tips") prof.tweaks.disable_win11_ads_tips = to_bool(v, false);
            else if (k == "disable_telemetry_nags") prof.tweaks.disable_telemetry_nags = to_bool(v, false);
            else if (k == "disable_smartscreen_nag") prof.tweaks.disable_smartscreen_nag = to_bool(v, false);
            else if (k == "disable_wu_driver_updates") prof.tweaks.disable_wu_driver_updates = to_bool(v, false);
            else if (k == "disable_fast_startup") prof.tweaks.disable_fast_startup = to_bool(v, false);
            else if (k == "io_disable_last_access") prof.tweaks.io_disable_last_access = to_bool(v, false);
            else if (k == "io_disable_8dot3") prof.tweaks.io_disable_8dot3 = to_bool(v, false);
            else if (k == "io_ntfs_mem_usage") prof.tweaks.io_ntfs_mem_usage = to_bool(v, false);
            else if (k == "io_long_paths") prof.tweaks.io_long_paths = to_bool(v, false);
            else if (k == "io_disable_wsearch") prof.tweaks.io_disable_wsearch = to_bool(v, false);
            else if (k == "io_disable_sysmain") prof.tweaks.io_disable_sysmain = to_bool(v, false);
            else if (k == "io_disable_net_throttle") prof.tweaks.io_disable_net_throttle = to_bool(v, false);
            else if (k == "io_disable_paging_exec") prof.tweaks.io_disable_paging_exec = to_bool(v, false);
            else if (k == "perf_disable_mpo") prof.tweaks.perf_disable_mpo = to_bool(v, false);
            else if (k == "perf_disable_gamedvr") prof.tweaks.perf_disable_gamedvr = to_bool(v, false);
            else if (k == "perf_disable_mouse_accel") prof.tweaks.perf_disable_mouse_accel = to_bool(v, false);
            else if (k == "perf_enable_hags") prof.tweaks.perf_enable_hags = to_bool(v, false);
            else if (k == "perf_disable_nagle") prof.tweaks.perf_disable_nagle = to_bool(v, false);
            else if (k == "perf_priority_sep") {
                int pv = std::atoi(v.c_str());
                if (pv >= 0 && pv <= 64) prof.tweaks.perf_priority_sep = pv;
            }
            else if (k == "wu_block_auto_reboot") prof.tweaks.wu_block_auto_reboot = to_bool(v, false);
            else if (k == "wu_target_version") prof.tweaks.wu_target_version = v;
            else if (k == "ctx_open_cmd_here") prof.tweaks.ctx_open_cmd_here = to_bool(v, false);
            else if (k == "ctx_copy_full_path") prof.tweaks.ctx_copy_full_path = to_bool(v, false);
            else if (k == "ctx_sha256_hash") prof.tweaks.ctx_sha256_hash = to_bool(v, false);
            else if (k == "ctx_take_ownership") prof.tweaks.ctx_take_ownership = to_bool(v, false);
        } else if (section == "uwpdisabled") {
            if (!k.empty() && to_bool(v, false)) {
                prof.disabled_uwp_ids.push_back(k);
            }
        }
    }
    return prof;
}

bool save_portable_profile_file(const std::string& path, const PortableProfile& prof) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return false;
    std::string data = serialize_portable_profile(prof);
    ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
    return ofs.good();
}

bool load_portable_profile_file(const std::string& path, PortableProfile& out) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) return false;
    std::ostringstream ss;
    ss << ifs.rdbuf();
    out = parse_portable_profile(ss.str());
    return true;
}

} // namespace w32b
