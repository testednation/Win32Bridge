#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/routes.h"
#include "w32b/shells.h"
#include "w32b/uri.h"
#include "w32b/wifi_xml.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <cstdio>
#include <string>

namespace w32b {

static int run_self_test(HINSTANCE hInst) {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* fp = nullptr;
        freopen_s(&fp, "CONOUT$", "w", stdout);
        freopen_s(&fp, "CONOUT$", "w", stderr);
    }

    int failures = 0;
    auto check = [&](bool cond, const char* name) {
        if (!cond) {
            printf("[FAIL] %s\n", name);
            ++failures;
        } else {
            printf("[PASS] %s\n", name);
        }
    };

    // 1. Embedded Icon Resource (ID 101)
    HICON ic_big = get_app_icon(hInst, false);
    HICON ic_sm  = get_app_icon(hInst, true);
    check(ic_big != nullptr && ic_sm != nullptr, "Embedded Win32Bridge icon resource (101) loads");

    // 2. Versioned/sibling exe resolution
    std::wstring self_path = get_exe_path();
    std::wstring found_gui = find_sibling_exe(L"Win32Bridge.exe");
    check(!self_path.empty() && found_gui == self_path, "find_sibling_exe resolves current Win32Bridge binary (versioned-safe)");

    // 3. Built-in route table & URI dispatch checks
    auto r_wifi = resolve_route(parse_uri("ms-settings:network-wifi"));
    check(r_wifi.matched && r_wifi.action == "wifi", "Route ms-settings:network-wifi -> wifi");
    auto r_clip = resolve_route(parse_uri("ms-settings:clipboard"));
    check(r_clip.matched && r_clip.action == "clipboard", "Route ms-settings:clipboard -> clipboard");
    auto r_msdt = resolve_route(parse_uri("ms-msdt:/id PCWDiagnostic"));
    check(r_msdt.matched && r_msdt.kind == RouteKind::BlockStub, "Route ms-msdt: blocked safely");

    // 4. Multi-shell catalog presence
    check(known_shells().size() >= 9, "Multi-shell catalog includes >= 9 third-party shells");

    // 5. Netsh Wi-Fi fallback parser test
    const char* sample_netsh =
        "SSID 1 : HomeFiber_5G\r\n"
        "    Authentication          : WPA2-Personal\r\n"
        "    BSSID 1                 : aa:bb:cc:dd:ee:ff\r\n"
        "         Signal             : 88%\r\n";
    auto nets = parse_netsh_wlan_networks(sample_netsh);
    check(nets.size() == 1 && nets[0].ssid == "HomeFiber_5G" && nets[0].signal_pct == 88 && nets[0].secured,
          "netsh Wi-Fi fallback parser extracts SSID, signal %, and security");

    // 6. Theme & XP compat helpers
    check(get_tick_ms64() > 0, "XP-compatible get_tick_ms64() returns live tick count");

    printf("Self-test summary: %d failure(s).\n", failures);
    return failures == 0 ? 0 : 1;
}

int dispatch_applet_by_id(HINSTANCE hInst, const std::string& applet_id, const std::wstring& uri) {
    std::string id = to_lower_ascii(applet_id);
    if (id.empty() || id == "hub")              return run_hub_window(hInst, -1);
    if (id == "hub-simple")                     return run_hub_window(hInst, 1);
    if (id == "hub-advanced")                   return run_hub_window(hInst, 0);
    if (id == "tray")                           return run_tray_companion(hInst);
    if (id == "wifi")                           return run_applet_wifi(hInst, uri);
    if (id == "sound")                          return run_applet_sound(hInst, uri);
    if (id == "display")                        return run_applet_display(hInst, uri);
    if (id == "update")                         return run_applet_update(hInst, uri);
    if (id == "privacy")                        return run_applet_privacy(hInst, uri);
    if (id == "bluetooth")                      return run_applet_bluetooth_apps(hInst, uri, 0);
    if (id == "apps")                           return run_applet_bluetooth_apps(hInst, uri, 1);
    if (id == "uwp")                            return run_applet_uwp_manager(hInst, uri);
    if (id == "tweaks")                         return run_applet_tweaks_shells(hInst, uri, 0);
    if (id == "fixes" || id == "annoyances")    return run_applet_tweaks_shells(hInst, uri, 1);
    if (id == "io" || id == "iotweaks")         return run_applet_tweaks_shells(hInst, uri, 2);
    if (id == "shells")                         return run_applet_tweaks_shells(hInst, uri, 3);
    if (id == "defaultapps")                    return run_applet_default_apps(hInst, uri);
    if (id == "perf" || id == "dns")            return run_applet_perf_net(hInst, uri, 0);
    if (id == "gpu" || id == "latency")         return run_applet_perf_net(hInst, uri, 1);
    if (id == "power" || id == "smart")         return run_applet_perf_net(hInst, uri, 2);
    if (id == "rescue" || id == "repair")       return run_applet_rescue(hInst, uri, 0);
    if (id == "snapshots" || id == "rollback")  return run_applet_rescue(hInst, uri, 1);
    if (id == "diskspace" || id == "storage")   return run_applet_powertools(hInst, uri, 0);
    if (id == "contextmenu" || id == "ctxmenu") return run_applet_powertools(hInst, uri, 1);
    if (id == "accounts" || id == "users")      return run_applet_powertools(hInst, uri, 2);
    if (id == "flyout-net")                     return run_flyout_network(hInst, uri);
    if (id == "flyout-controls")                return run_flyout_quickcontrols(hInst, uri);
    if (id == "flyout-project")                 return run_flyout_projection(hInst, uri);
    if (id == "flyout-clip")                    return run_flyout_screenclip(hInst, uri);
    if (id == "flyout-emoji")                   return run_flyout_emoji(hInst, uri);
    if (id == "clipboard")                      return run_flyout_clipboard(hInst, uri);
    if (id == "desktops")                       return run_flyout_desktops(hInst, uri);
    if (id == "defender")                       return run_app_defender(hInst, uri);
    if (id == "clock")                          return run_app_clock(hInst, uri);
    if (id == "store")                          return run_app_store(hInst, uri);
    if (id == "photos")                         return run_app_photos(hInst, uri);
    if (id == "search")                         return run_app_search(hInst, uri);
    if (id == "recorder")                       return run_app_recorder(hInst, uri);
    if (id == "camera")                         return run_app_camera(hInst, uri);
    return run_hub_window(hInst, -1);
}

} // namespace w32b

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    w32b::init_dpi_and_controls();
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::string applet_id = "hub";
    std::wstring uri;
    std::wstring apply_profile_path;
    bool self_test = false;
    bool silent = false;

    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--tray") {
                applet_id = "tray";
            } else if (a == L"--simple") {
                applet_id = "hub-simple";
            } else if (a == L"--advanced") {
                applet_id = "hub-advanced";
            } else if (a == L"--self-test") {
                self_test = true;
            } else if (a == L"--silent" || a == L"/silent") {
                silent = true;
            } else if (a == L"--apply-profile" && i + 1 < argc) {
                apply_profile_path = argv[++i];
            } else if (a == L"--applet" && i + 1 < argc) {
                applet_id = w32b::wide_to_utf8(argv[++i]);
            } else if (a == L"--uri" && i + 1 < argc) {
                uri = argv[++i];
            } else if (a.find(L':') != std::wstring::npos && uri.empty()) {
                uri = a;
            }
        }
        LocalFree(argv);
    }

    int rc = 0;
    if (self_test) {
        rc = w32b::run_self_test(hInst);
    } else if (!apply_profile_path.empty()) {
        rc = w32b::apply_portable_profile_cli(apply_profile_path, silent);
    } else {
        rc = w32b::dispatch_applet_by_id(hInst, applet_id, uri);
    }

    if (SUCCEEDED(hr_com)) CoUninitialize();
    return rc;
}

#endif // _WIN32
