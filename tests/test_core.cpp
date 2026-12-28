#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/routes.h"
#include "w32b/shells.h"
#include "w32b/snapshot.h"
#include "w32b/uri.h"
#include "w32b/uwp_manager.h"
#include "w32b/wifi_xml.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_set>

static int g_failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " — " #expr << "\n"; \
        ++g_failures; \
    } \
} while (0)

static void test_uri_parsing() {
    auto u1 = w32b::parse_uri("ms-settings:network-wifi");
    CHECK(u1.valid);
    CHECK(u1.scheme == "ms-settings");
    CHECK(u1.target == "network-wifi");

    auto u2 = w32b::parse_uri("  \"MS-SETTINGS://Display-Advanced/?hdr=1&scale=150#top\" ");
    CHECK(u2.valid);
    CHECK(u2.scheme == "ms-settings");
    CHECK(u2.target == "display-advanced");
    CHECK(u2.param("hdr") == "1");
    CHECK(u2.param("SCALE") == "150");

    auto u3 = w32b::parse_uri("ms-availablenetworks:");
    CHECK(u3.valid);
    CHECK(u3.scheme == "ms-availablenetworks");
    CHECK(u3.target.empty());

    auto bad1 = w32b::parse_uri("not a uri");
    CHECK(!bad1.valid);

    auto bad2 = w32b::parse_uri(":missing-scheme");
    CHECK(!bad2.valid);
}

static void test_edge_redirect() {
    auto u1 = w32b::parse_uri("microsoft-edge:?url=https%3A%2F%2Fexample.com%2Fdocs%3Fa%3D1");
    CHECK(w32b::extract_edge_redirect_url(u1) == "https://example.com/docs?a=1");

    // Double-encoded URL from Windows Search/Widgets
    auto u2 = w32b::parse_uri("microsoft-edge:?launchContext1=Microsoft.Windows.Search&url=https%253A%252F%252Fgithub.com%252Ftestednation");
    CHECK(w32b::extract_edge_redirect_url(u2) == "https://github.com/testednation");

    // Direct URL form
    auto u3 = w32b::parse_uri("microsoft-edge:https://example.org/path?x=2");
    CHECK(w32b::extract_edge_redirect_url(u3) == "https://example.org/path?x=2");

    // Non-http schemes must be rejected for security (e.g. javascript:, file:)
    auto evil = w32b::parse_uri("microsoft-edge:?url=javascript%3Aalert(1)");
    CHECK(w32b::extract_edge_redirect_url(evil).empty());

    auto evil_file = w32b::parse_uri("microsoft-edge:file:///C:/Windows/System32/cmd.exe");
    CHECK(w32b::extract_edge_redirect_url(evil_file).empty());
}

static void test_search_ms_security() {
    // Legitimate local search
    auto local = w32b::parse_uri("search-ms:query=invoice&crumb=location:C%3A%5CUsers%5CAlice%5CDocuments");
    auto sq_local = w32b::extract_search_ms_query(local);
    CHECK(sq_local.query == "invoice");
    CHECK(!sq_local.blocked_remote);
    CHECK(sq_local.local_location == "C:\\Users\\Alice\\Documents");

    // Phishing remote UNC/SMB share MUST be blocked
    auto unc = w32b::parse_uri("search-ms:displayname=Invoices&crumb=location:%5C%5Cevil.example%5Cshare&query=pdf");
    auto sq_unc = w32b::extract_search_ms_query(unc);
    CHECK(sq_unc.blocked_remote);
    CHECK(sq_unc.local_location.empty());

    // WebDAV / http location MUST be blocked
    auto dav = w32b::parse_uri("search-ms:crumb=location:https%3A%2F%2Fevil.example%2Fdav");
    auto sq_dav = w32b::extract_search_ms_query(dav);
    CHECK(sq_dav.blocked_remote);
    CHECK(sq_dav.local_location.empty());
}

static void test_routing_table() {
    const auto& routes = w32b::builtin_routes();
    CHECK(routes.size() >= 150);

    // Exact Settings -> BuiltInApplet
    auto r_wifi = w32b::resolve_route(w32b::parse_uri("ms-settings:network-wifi"));
    CHECK(r_wifi.matched);
    CHECK(r_wifi.kind == w32b::RouteKind::BuiltInApplet);
    CHECK(r_wifi.action == "wifi");

    // Exact Settings -> Classic ShellCommand
    auto r_time = w32b::resolve_route(w32b::parse_uri("ms-settings:dateandtime"));
    CHECK(r_time.matched);
    CHECK(r_time.kind == w32b::RouteKind::ShellCommand);
    CHECK(r_time.action == "control.exe timedate.cpl");

    // Prefix fallback inside ms-settings:
    auto r_wu_sub = w32b::resolve_route(w32b::parse_uri("ms-settings:windowsupdate-optionalupdates"));
    CHECK(r_wu_sub.matched);
    CHECK(r_wu_sub.action == "update");

    // Unknown ms-settings: falls back to hub
    auto r_unknown = w32b::resolve_route(w32b::parse_uri("ms-settings:brand-new-win12-page"));
    CHECK(r_unknown.matched);
    CHECK(r_unknown.action == "hub");

    // Shell flyouts
    auto r_clip = w32b::resolve_route(w32b::parse_uri("ms-screenclip:"));
    CHECK(r_clip.matched && r_clip.action == "flyout-clip");

    auto r_proj = w32b::resolve_route(w32b::parse_uri("ms-projection:"));
    CHECK(r_proj.matched && r_proj.action == "flyout-project");

    // Security block (Follina)
    auto r_msdt = w32b::resolve_route(w32b::parse_uri("ms-msdt:/id PCWDiagnostic"));
    CHECK(r_msdt.matched && r_msdt.kind == w32b::RouteKind::BlockStub);

    // Edge redirect
    auto r_edge = w32b::resolve_route(w32b::parse_uri("microsoft-edge:?url=https://example.com"));
    CHECK(r_edge.matched && r_edge.kind == w32b::RouteKind::EdgeRedirect);

    // Managed schemes deduplicated
    auto schemes = w32b::managed_schemes();
    CHECK(schemes.size() >= 30);
    std::unordered_set<std::string> uniq;
    for (const auto& s : schemes) {
        CHECK(uniq.insert(s.scheme).second);
    }
}

static void test_config_ini_and_overrides() {
    const std::string ini =
        "[General]\n"
        "redirect_settings=1\n"
        "redirect_edge=0\n"
        "log_blocked_uris=true\n"
        "custom_browser=C:\\Program Files\\Firefox\\firefox.exe\n"
        "\n"
        "[Overrides]\n"
        "ms-settings:display=control.exe desk.cpl\n"
        "ms-clock=block\n"
        "ms-photos=applet:search\n";

    w32b::UserConfig cfg = w32b::parse_config_ini(ini);
    CHECK(cfg.redirect_settings == true);
    CHECK(cfg.redirect_edge == false);
    CHECK(cfg.log_blocked_uris == true);
    CHECK(cfg.custom_browser == "C:\\Program Files\\Firefox\\firefox.exe");

    auto r1 = w32b::resolve_route(w32b::parse_uri("ms-settings:display"), &cfg);
    CHECK(r1.from_user_config);
    CHECK(r1.kind == w32b::RouteKind::UserCustom);
    CHECK(r1.action == "control.exe desk.cpl");

    auto r2 = w32b::resolve_route(w32b::parse_uri("ms-clock:"), &cfg);
    CHECK(r2.from_user_config);
    CHECK(r2.kind == w32b::RouteKind::BlockStub);

    auto r3 = w32b::resolve_route(w32b::parse_uri("ms-photos:"), &cfg);
    CHECK(r3.from_user_config);
    CHECK(r3.kind == w32b::RouteKind::BuiltInApplet);
    CHECK(r3.action == "search");

    // Round-trip serialization
    std::string serialized = w32b::serialize_config_ini(cfg);
    w32b::UserConfig cfg2 = w32b::parse_config_ini(serialized);
    CHECK(cfg2.redirect_edge == false);
    CHECK(cfg2.log_blocked_uris == true);
    CHECK(cfg2.custom_browser == cfg.custom_browser);
    CHECK(cfg2.overrides.size() == 3);
}

static void test_wifi_xml_profiles() {
    // 1. WPA2-Personal with special XML characters in SSID & passphrase
    w32b::WifiProfileSpec wpa2;
    wpa2.ssid = "Cafe & <Home>";
    wpa2.passphrase = "P@ss<123>&'\"";
    wpa2.security = w32b::WifiSecurityType::Wpa2Personal;
    wpa2.auto_connect = true;
    std::string err;
    std::string xml2 = w32b::generate_wlan_profile_xml(wpa2, &err);
    CHECK(!xml2.empty());
    CHECK(err.empty());
    CHECK(xml2.find("<authentication>WPA2PSK</authentication>") != std::string::npos);
    CHECK(xml2.find("<encryption>AES</encryption>") != std::string::npos);
    CHECK(xml2.find("<name>Cafe &amp; &lt;Home&gt;</name>") != std::string::npos);
    CHECK(xml2.find("<keyMaterial>P@ss&lt;123&gt;&amp;&apos;&quot;</keyMaterial>") != std::string::npos);
    CHECK(xml2.find("<hex>" + w32b::to_hex_upper(wpa2.ssid) + "</hex>") != std::string::npos);

    // 2. WPA3-Personal (SAE) + Hidden SSID + manual mode
    w32b::WifiProfileSpec wpa3;
    wpa3.ssid = "Lab6GHz";
    wpa3.passphrase = "supersecretwpa3key";
    wpa3.security = w32b::WifiSecurityType::Wpa3Personal;
    wpa3.auto_connect = false;
    wpa3.hidden_ssid = true;
    std::string xml3 = w32b::generate_wlan_profile_xml(wpa3, &err);
    CHECK(!xml3.empty());
    CHECK(xml3.find("<authentication>WPA3SAE</authentication>") != std::string::npos);
    CHECK(xml3.find("<nonBroadcast>true</nonBroadcast>") != std::string::npos);
    CHECK(xml3.find("<connectionMode>manual</connectionMode>") != std::string::npos);
    CHECK(xml3.find("transitionMode") != std::string::npos);

    // 3. Open network (no sharedKey element)
    w32b::WifiProfileSpec open_net;
    open_net.ssid = "PublicGuest";
    open_net.security = w32b::WifiSecurityType::Open;
    std::string xml_open = w32b::generate_wlan_profile_xml(open_net, &err);
    CHECK(!xml_open.empty());
    CHECK(xml_open.find("<authentication>open</authentication>") != std::string::npos);
    CHECK(xml_open.find("<encryption>none</encryption>") != std::string::npos);
    CHECK(xml_open.find("<sharedKey>") == std::string::npos);

    // 4. Validation failures
    w32b::WifiProfileSpec short_pw;
    short_pw.ssid = "TestNet";
    short_pw.passphrase = "short";
    short_pw.security = w32b::WifiSecurityType::Wpa2Personal;
    CHECK(w32b::generate_wlan_profile_xml(short_pw, &err).empty());
    CHECK(!err.empty());

    w32b::WifiProfileSpec long_ssid;
    long_ssid.ssid = std::string(33, 'A');
    long_ssid.security = w32b::WifiSecurityType::Open;
    CHECK(w32b::generate_wlan_profile_xml(long_ssid, &err).empty());
}

static void test_uwp_manager_core() {
    const auto& cat = w32b::uwp_catalog();
    CHECK(cat.size() >= 35);

    // Unique component IDs
    std::unordered_set<std::string> ids;
    for (const auto& c : cat) {
        CHECK(ids.insert(c.id).second);
    }

    // Rename path round-trip & idempotency
    std::string orig = "C:\\Windows\\SystemApps\\Microsoft.Windows.ShellExperienceHost_cw5n1h2txyewy";
    std::string dis = w32b::make_disabled_rename_path(orig);
    CHECK(dis == orig + ".w32b_disabled");
    CHECK(w32b::make_disabled_rename_path(dis) == dis); // idempotent
    CHECK(w32b::strip_disabled_rename_suffix(dis) == orig);
    CHECK(w32b::strip_disabled_rename_suffix(orig).empty());

    // Pattern safety (injection defense)
    CHECK(w32b::is_safe_appx_pattern("Microsoft.WindowsStore*"));
    CHECK(w32b::is_safe_appx_pattern("MicrosoftWindows.Client.WebExperience*"));
    CHECK(!w32b::is_safe_appx_pattern("foo'; Remove-Item C:\\ -Recurse; '"));
    CHECK(!w32b::is_safe_appx_pattern("bad pattern with spaces"));

    // PowerShell script builder skips unsafe patterns cleanly
    std::string ps = w32b::build_appx_removal_ps_script({"Microsoft.Copilot*", "evil;calc"});
    CHECK(ps.find("Microsoft.Copilot*") != std::string::npos);
    CHECK(ps.find("Remove-AppxProvisionedPackage") != std::string::npos);
    CHECK(ps.find("evil;calc") == std::string::npos);

    // Undo manifest round-trip
    std::vector<w32b::UwpUndoRecord> recs = {
        {"rename", "C:\\Windows\\ImmersiveControlPanel\\SystemSettings.exe",
                   "C:\\Windows\\ImmersiveControlPanel\\SystemSettings.exe.w32b_disabled"},
        {"ifeo",   "Widgets.exe", "1"},
        {"service","DiagTrack",   "2"}
    };
    std::string text = w32b::serialize_uwp_undo_records(recs);
    auto parsed = w32b::parse_uwp_undo_records(text);
    CHECK(parsed.size() == 3);
    CHECK(parsed[0].kind == "rename" && parsed[0].target == recs[0].target);
    CHECK(parsed[2].kind == "service" && parsed[2].backup_value == "2");
}

static void test_shells_and_portable_profile() {
    const auto& shells = w32b::known_shells();
    CHECK(shells.size() >= 9);
    CHECK(w32b::find_shell_by_id("openshell") != nullptr);
    CHECK(w32b::find_shell_by_id("retrobar") != nullptr);
    CHECK(w32b::find_shell_by_id("cairo") != nullptr);
    CHECK(w32b::find_shell_by_id("blackbox") != nullptr);
    CHECK(w32b::find_shell_by_id("windhawk") != nullptr);
    CHECK(w32b::find_shell_by_id("explorerpatcher") != nullptr);

    w32b::PortableProfile prof;
    prof.config.theme_mode = "dark";
    prof.config.preferred_shell_id = "retrobar";
    prof.config.custom_shell_path = "C:\\Shells\\MyCustomShell.exe";
    prof.config.clipboard_max_items = 80;
    prof.config.overrides["ms-settings:display"] = "applet:display";
    prof.tweaks.classic_context_menu = true;
    prof.tweaks.disable_recall_ai = true;
    prof.tweaks.show_clock_seconds = true;
    prof.disabled_uwp_ids = {"widgets", "copilot", "feedback"};

    std::string raw = w32b::serialize_portable_profile(prof);
    w32b::PortableProfile back = w32b::parse_portable_profile(raw);
    CHECK(back.config.theme_mode == "dark");
    CHECK(back.config.preferred_shell_id == "retrobar");
    CHECK(back.config.custom_shell_path == "C:\\Shells\\MyCustomShell.exe");
    CHECK(back.config.clipboard_max_items == 80);
    CHECK(back.tweaks.classic_context_menu == true);
    CHECK(back.tweaks.disable_recall_ai == true);
    CHECK(back.tweaks.show_clock_seconds == true);
    CHECK(back.disabled_uwp_ids.size() == 3);

    // Win11 Annoyances & Fixes round-trip (ucpd.sys, 24H2 SMB sharing, Open File warning, etc.)
    w32b::PortableProfile w11;
    w11.tweaks.disable_ucpd_driver = true;
    w11.tweaks.fix_win11_smb_sharing = true;
    w11.tweaks.disable_open_file_warning = true;
    w11.tweaks.disable_win11_ads_tips = true;
    w11.tweaks.disable_telemetry_nags = true;
    w11.tweaks.disable_smartscreen_nag = true;
    w11.tweaks.disable_wu_driver_updates = true;
    w11.tweaks.disable_fast_startup = true;
    std::string w11_txt = w32b::serialize_portable_profile(w11);
    CHECK(w11_txt.find("disable_ucpd_driver=1") != std::string::npos);
    CHECK(w11_txt.find("fix_win11_smb_sharing=1") != std::string::npos);
    CHECK(w11_txt.find("disable_open_file_warning=1") != std::string::npos);
    w32b::PortableProfile w11_back = w32b::parse_portable_profile(w11_txt);
    CHECK(w11_back.tweaks.disable_ucpd_driver == true);
    CHECK(w11_back.tweaks.fix_win11_smb_sharing == true);
    CHECK(w11_back.tweaks.disable_open_file_warning == true);
    CHECK(w11_back.tweaks.disable_win11_ads_tips == true);
    CHECK(w11_back.tweaks.disable_telemetry_nags == true);
    CHECK(w11_back.tweaks.disable_smartscreen_nag == true);
    CHECK(w11_back.tweaks.disable_wu_driver_updates == true);
    CHECK(w11_back.tweaks.disable_fast_startup == true);

    // Disk & Network I/O tweaks round-trip
    w32b::PortableProfile io;
    io.tweaks.io_disable_last_access = true;
    io.tweaks.io_disable_8dot3 = true;
    io.tweaks.io_ntfs_mem_usage = true;
    io.tweaks.io_long_paths = true;
    io.tweaks.io_disable_wsearch = true;
    io.tweaks.io_disable_sysmain = true;
    io.tweaks.io_disable_net_throttle = true;
    io.tweaks.io_disable_paging_exec = true;
    std::string io_txt = w32b::serialize_portable_profile(io);
    CHECK(io_txt.find("io_disable_last_access=1") != std::string::npos);
    CHECK(io_txt.find("io_disable_net_throttle=1") != std::string::npos);
    w32b::PortableProfile io_back = w32b::parse_portable_profile(io_txt);
    CHECK(io_back.tweaks.io_disable_last_access == true);
    CHECK(io_back.tweaks.io_disable_8dot3 == true);
    CHECK(io_back.tweaks.io_ntfs_mem_usage == true);
    CHECK(io_back.tweaks.io_long_paths == true);
    CHECK(io_back.tweaks.io_disable_wsearch == true);
    CHECK(io_back.tweaks.io_disable_sysmain == true);
    CHECK(io_back.tweaks.io_disable_net_throttle == true);
    CHECK(io_back.tweaks.io_disable_paging_exec == true);
}

static void test_netsh_wifi_parsers_and_simple_mode() {
    // 1. netsh wlan show networks mode=bssid (with duplicate multi-BSSID entries & WPA3/Open)
    const char* netsh_nets =
        "Interface name : Wi-Fi\r\n"
        "There are 3 networks currently visible.\r\n\r\n"
        "SSID 1 : CoffeeShop_Free\r\n"
        "    Network type            : Infrastructure\r\n"
        "    Authentication          : Open\r\n"
        "    Encryption              : None\r\n"
        "    BSSID 1                 : 11:22:33:44:55:66\r\n"
        "         Signal             : 54%\r\n\r\n"
        "SSID 2 : HomeFiber_6E\r\n"
        "    Network type            : Infrastructure\r\n"
        "    Authentication          : WPA3-Personal\r\n"
        "    Encryption              : CCMP\r\n"
        "    BSSID 1                 : aa:bb:cc:dd:ee:01\r\n"
        "         Signal             : 72%\r\n"
        "    BSSID 2                 : aa:bb:cc:dd:ee:02\r\n"
        "         Signal             : 94%\r\n\r\n"
        "SSID 3 : HomeFiber_6E\r\n"
        "    Authentication          : WPA3-Personal\r\n"
        "    BSSID 1                 : aa:bb:cc:dd:ee:03\r\n"
        "         Signal             : 61%\r\n";

    auto nets = w32b::parse_netsh_wlan_networks(netsh_nets);
    CHECK(nets.size() == 2); // deduplicated HomeFiber_6E
    CHECK(nets[0].ssid == "CoffeeShop_Free" && !nets[0].secured && nets[0].signal_pct == 54);
    CHECK(nets[1].ssid == "HomeFiber_6E" && nets[1].secured && nets[1].wpa3 && nets[1].signal_pct == 94);

    // 2. netsh wlan show profiles
    const char* netsh_profs =
        "Profiles on interface Wi-Fi:\r\n"
        "    All User Profile     : HomeFiber_6E\r\n"
        "    All User Profile     : OfficeCorp\r\n"
        "    All User Profile     : HomeFiber_6E\r\n";
    auto profs = w32b::parse_netsh_wlan_profiles(netsh_profs);
    CHECK(profs.size() == 2);
    CHECK(profs[0] == "HomeFiber_6E" && profs[1] == "OfficeCorp");

    // 3. netsh wlan show interfaces (connected vs disconnected)
    const char* netsh_if_conn =
        "    State                  : connected\r\n"
        "    SSID                   : HomeFiber_6E\r\n";
    const char* netsh_if_disc =
        "    State                  : disconnected\r\n"
        "    SSID                   : HomeFiber_6E\r\n";
    CHECK(w32b::parse_netsh_connected_ssid(netsh_if_conn) == "HomeFiber_6E");
    CHECK(w32b::parse_netsh_connected_ssid(netsh_if_disc).empty());

    // 4. simple_mode config persistence (default true, toggleable to false)
    w32b::UserConfig def_cfg = w32b::parse_config_ini("");
    CHECK(def_cfg.simple_mode == true);
    def_cfg.simple_mode = false;
    std::string ini = w32b::serialize_config_ini(def_cfg);
    CHECK(ini.find("simple_mode=0") != std::string::npos);
    w32b::UserConfig parsed = w32b::parse_config_ini(ini);
    CHECK(parsed.simple_mode == false);
}

static void test_v3_snapshots_profiles_and_routes() {
    // 1. Round-trip v3.0 GPU/Latency, Windows Update Policy & Context Menu Verbs in .w32b
    w32b::PortableProfile p;
    p.tweaks.perf_disable_mpo = true;
    p.tweaks.perf_disable_gamedvr = true;
    p.tweaks.perf_disable_mouse_accel = true;
    p.tweaks.perf_enable_hags = true;
    p.tweaks.perf_disable_nagle = true;
    p.tweaks.perf_priority_sep = 38;
    p.tweaks.wu_block_auto_reboot = true;
    p.tweaks.wu_target_version = "24H2";
    p.tweaks.ctx_open_cmd_here = true;
    p.tweaks.ctx_copy_full_path = true;
    p.tweaks.ctx_sha256_hash = true;
    p.tweaks.ctx_take_ownership = true;

    std::string txt = w32b::serialize_portable_profile(p);
    w32b::PortableProfile p2 = w32b::parse_portable_profile(txt);
    CHECK(p2.tweaks.perf_disable_mpo == true);
    CHECK(p2.tweaks.perf_disable_gamedvr == true);
    CHECK(p2.tweaks.perf_disable_mouse_accel == true);
    CHECK(p2.tweaks.perf_enable_hags == true);
    CHECK(p2.tweaks.perf_disable_nagle == true);
    CHECK(p2.tweaks.perf_priority_sep == 38);
    CHECK(p2.tweaks.wu_block_auto_reboot == true);
    CHECK(p2.tweaks.wu_target_version == "24H2");
    CHECK(p2.tweaks.ctx_open_cmd_here == true);
    CHECK(p2.tweaks.ctx_copy_full_path == true);
    CHECK(p2.tweaks.ctx_sha256_hash == true);
    CHECK(p2.tweaks.ctx_take_ownership == true);

    // 2. Snapshot filename generation, parsing, disk save, newest-first listing & deletion
    std::string fn = w32b::make_snapshot_filename("Before Win11 Fixes!", "20261225_101530");
    CHECK(fn == "20261225_101530_Before-Win11-Fixes.w32b");
    std::string ts, lbl;
    CHECK(w32b::parse_snapshot_filename(fn, ts, lbl));
    CHECK(ts == "2026-12-25 10:15:30");
    CHECK(lbl == "Before Win11 Fixes");

#ifdef _WIN32
    const char* env_tmp = std::getenv("TEMP");
    const std::string tmp_dir = env_tmp ? (std::string(env_tmp) + "\\w32b_test_snaps") : "w32b_test_snaps";
#else
    const std::string tmp_dir = "/tmp/w32b_test_snaps";
#endif
    std::string path1, path2;
    CHECK(w32b::save_snapshot_bundle(tmp_dir, "First Check", p, &path1, "20261225_090000"));
    CHECK(w32b::save_snapshot_bundle(tmp_dir, "Second Check", p, &path2, "20261225_120000"));
    auto snaps = w32b::list_snapshot_bundles(tmp_dir);
    CHECK(snaps.size() >= 2);
    CHECK(snaps[0].filename == "20261225_120000_Second-Check.w32b");
    CHECK(w32b::delete_snapshot_bundle(path1));
    CHECK(w32b::delete_snapshot_bundle(path2));

    // 3. New v3.0 built-in Win32 routes
    auto r_stor = w32b::resolve_route(w32b::parse_uri("ms-settings:storagesense"));
    CHECK(r_stor.matched && r_stor.kind == w32b::RouteKind::BuiltInApplet && r_stor.action == "diskspace");
    auto r_acc = w32b::resolve_route(w32b::parse_uri("ms-settings:accounts"));
    CHECK(r_acc.matched && r_acc.kind == w32b::RouteKind::BuiltInApplet && r_acc.action == "accounts");
    auto r_pwr = w32b::resolve_route(w32b::parse_uri("ms-settings:powersleep"));
    CHECK(r_pwr.matched && r_pwr.kind == w32b::RouteKind::BuiltInApplet && r_pwr.action == "power");
    auto r_res = w32b::resolve_route(w32b::parse_uri("ms-settings:troubleshoot"));
    CHECK(r_res.matched && r_res.kind == w32b::RouteKind::BuiltInApplet && r_res.action == "rescue");
    auto r_rec = w32b::resolve_route(w32b::parse_uri("ms-settings:recovery"));
    CHECK(r_rec.matched && r_rec.kind == w32b::RouteKind::BuiltInApplet && r_rec.action == "snapshots");
}

void test_v32_remove_all_uwp_scripts() {
    std::string safe_ps = w32b::build_remove_all_uwp_ps_script(true, "C:\\Users\\Test\\uwp_backup.txt");
    CHECK(safe_ps.find("Remove-AppxPackage -AllUsers") != std::string::npos);
    CHECK(safe_ps.find("Remove-AppxProvisionedPackage -Online") != std::string::npos);
    CHECK(safe_ps.find("Microsoft.WindowsStore*") != std::string::npos);
    CHECK(safe_ps.find("Microsoft.VCLibs*") != std::string::npos);
    CHECK(safe_ps.find("uwp_backup.txt") != std::string::npos);

    std::string full_ps = w32b::build_remove_all_uwp_ps_script(false, "C:\\Users\\O'Neil\\uwp_backup.txt");
    CHECK(full_ps.find("Remove-AppxPackage -AllUsers") != std::string::npos);
    CHECK(full_ps.find("Microsoft.WindowsStore*") == std::string::npos);
    CHECK(full_ps.find("Microsoft.VCLibs*") != std::string::npos);
    CHECK(full_ps.find("O''Neil") != std::string::npos);

    std::string reg_ps = w32b::build_reregister_builtin_uwp_ps_script();
    CHECK(reg_ps.find("Add-AppxPackage -DisableDevelopmentMode -Register") != std::string::npos);
}

int main() {
    test_uri_parsing();
    test_edge_redirect();
    test_search_ms_security();
    test_routing_table();
    test_config_ini_and_overrides();
    test_wifi_xml_profiles();
    test_uwp_manager_core();
    test_shells_and_portable_profile();
    test_netsh_wifi_parsers_and_simple_mode();
    test_v3_snapshots_profiles_and_routes();
    test_v32_remove_all_uwp_scripts();

    if (g_failures == 0) {
        std::cout << "ALL WIN32BRIDGE CORE TESTS PASSED.\n";
        return 0;
    }
    std::cerr << g_failures << " test assertion(s) failed.\n";
    return 1;
}
