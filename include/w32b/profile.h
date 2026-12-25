#pragma once

#include "w32b/config.h"
#include <string>
#include <vector>

namespace w32b {

struct ShellTweakState {
    // Classic Explorer & Win10/11 UI Tweaks
    bool classic_context_menu = false;
    bool show_file_extensions = true;
    bool show_hidden_files = false;
    bool disable_lock_screen = false;
    bool disable_recall_ai = false;
    bool disable_bing_start_search = false;
    bool show_clock_seconds = false;
    bool disable_aero_shake = false;

    // Windows 11 Annoyances & Compatibility Fixes (100% Reversible)
    bool disable_ucpd_driver = false;         // ucpd.sys (User Choice Protection Driver) + UCPD velocity task
    bool fix_win11_smb_sharing = false;       // 24H2 SMB guest auth, signing relaxation, LinkedConnections, discovery
    bool disable_open_file_warning = false;   // SaveZoneInformation=1, LowRiskFileTypes, Intranet Zone 1806=0
    bool disable_win11_ads_tips = false;      // ContentDeliveryManager ads/tips/suggested apps + SCOOBE finish-setup nag
    bool disable_telemetry_nags = false;      // AllowTelemetry=0, AdvertisingInfo=0, TailoredExperiences=0
    bool disable_smartscreen_nag = false;     // Explorer SmartScreenEnabled=Off + EnableSmartScreen=0 (Advanced)
    bool disable_wu_driver_updates = false;   // ExcludeWUDriversInQualityUpdate=1 (Advanced)
    bool disable_fast_startup = false;        // HiberbootEnabled=0 (Advanced)

    // Disk, NTFS & Network I/O Tweaks (100% Reversible)
    bool io_disable_last_access = false;      // NtfsDisableLastAccessUpdate=0x80000001
    bool io_disable_8dot3 = false;            // NtfsDisable8dot3NameCreation=1
    bool io_ntfs_mem_usage = false;           // NtfsMemoryUsage=2
    bool io_long_paths = false;               // LongPathsEnabled=1
    bool io_disable_wsearch = false;          // WSearch service disabled
    bool io_disable_sysmain = false;          // SysMain / Superfetch disabled (Advanced)
    bool io_disable_net_throttle = false;     // NetworkThrottlingIndex=0xFFFFFFFF (Advanced)
    bool io_disable_paging_exec = false;      // DisablePagingExecutive=1 (Advanced)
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
