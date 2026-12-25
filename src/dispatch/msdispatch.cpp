#ifdef _WIN32

#include "w32b/config.h"
#include "w32b/registry.h"
#include "w32b/routes.h"
#include "w32b/uri.h"
#include "w32b/uwp_manager.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <shellapi.h>
#include <cstdio>
#include <fstream>
#include <string>

namespace {

void attach_parent_console_if_present() {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* fp = nullptr;
        freopen_s(&fp, "CONOUT$", "w", stdout);
        freopen_s(&fp, "CONOUT$", "w", stderr);
    }
}

void log_blocked_uri(const std::string& raw_uri, const std::string& reason) {
    std::wstring path = w32b::get_appdata_dir() + L"\\blocked.log";
    std::ofstream ofs(w32b::wide_to_utf8(path), std::ios::app);
    if (!ofs.is_open()) return;
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    char ts[64] = {};
    snprintf(ts, sizeof(ts), "%04u-%02u-%02u %02u:%02u:%02u",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    ofs << "[" << ts << "] BLOCKED (" << reason << "): " << raw_uri << "\n";
}

std::wstring replace_all(std::wstring s, const std::wstring& from, const std::wstring& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

int dispatch_uri(const std::wstring& raw_wuri, const w32b::UserConfig& cfg) {
    std::string raw_utf8 = w32b::wide_to_utf8(raw_wuri);
    w32b::ParsedUri uri = w32b::parse_uri(raw_utf8);
    if (!uri.valid) {
        // Not a valid URI — open Win32Bridge Control Center
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"");
        return 0;
    }

    w32b::ResolvedRoute route = w32b::resolve_route(uri, &cfg);
    if (!route.matched) {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"");
        return 0;
    }

    switch (route.kind) {
        case w32b::RouteKind::BlockStub:
            if (cfg.log_blocked_uris) {
                log_blocked_uri(uri.raw, route.description);
            }
            return 0;

        case w32b::RouteKind::EdgeRedirect: {
            std::string url = w32b::extract_edge_redirect_url(uri);
            if (!url.empty()) {
                w32b::launch_default_browser(w32b::utf8_to_wide(url),
                                             w32b::utf8_to_wide(cfg.custom_browser));
            }
            return 0;
        }

        case w32b::RouteKind::ShellCommand: {
            std::wstring cmd = w32b::utf8_to_wide(route.action);
            w32b::launch_shell_command(cmd);
            return 0;
        }

        case w32b::RouteKind::UserCustom: {
            std::wstring cmd = w32b::utf8_to_wide(route.action);
            cmd = replace_all(cmd, L"%1", raw_wuri);
            w32b::launch_shell_command(cmd);
            return 0;
        }

        case w32b::RouteKind::BuiltInApplet: {
            std::wstring args = L"--applet " + w32b::utf8_to_wide(route.action) +
                                L" --uri \"" + raw_wuri + L"\"";
            w32b::launch_sibling_exe(L"Win32Bridge.exe", args);
            return 0;
        }
    }
    return 0;
}

void print_help() {
    printf("Win32Bridge Protocol Dispatcher (msdispatch.exe v2.3.0)\n"
           "Usage:\n"
           "  msdispatch.exe <ms-uri>             Dispatch a Windows ms-* URI\n"
           "  msdispatch.exe --install            Install HKCU protocol overrides (with backup)\n"
           "  msdispatch.exe --uninstall          Remove Win32Bridge HKCU overrides\n"
           "  msdispatch.exe --status             Show current registration status\n"
           "  msdispatch.exe --list               List all built-in routes\n"
           "  msdispatch.exe --test <ms-uri>      Dry-run URI resolution without launching\n"
           "  msdispatch.exe --export-reg <file>  Export HKCU .reg file\n"
           "  msdispatch.exe --tweaks             Open Classic Explorer & Win10/11 Tweaks GUI\n"
           "  msdispatch.exe --shells             Open Multi-Shell Companion Bridge GUI (Any Shell)\n"
           "  msdispatch.exe --uwp                Open UWP Rename / Disable / Remove Manager GUI\n"
           "  msdispatch.exe --uwp-list           List all cataloged Windows 8-11 UWP components\n"
           "  msdispatch.exe --noop               Silent no-op stub (used by IFEO UWP disable)\n"
           "  msdispatch.exe --tray               Launch Taskbar Tray Companion & Clipboard History\n"
           "  msdispatch.exe --hub                Open Win32Bridge Control Center GUI\n");
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    // Fast path for IFEO UWP disable stub — exit immediately with zero I/O
    if (argc >= 2 && wcscmp(argv[1], L"--noop") == 0) {
        LocalFree(argv);
        return 0;
    }

    w32b::UserConfig cfg;
    w32b::load_config_file(w32b::get_config_path_utf8(), cfg);

    if (argc < 2) {
        LocalFree(argv);
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"");
        return 0;
    }

    std::wstring arg1 = argv[1];
    int rc = 0;

    if (arg1 == L"--help" || arg1 == L"-h" || arg1 == L"/?") {
        attach_parent_console_if_present();
        print_help();
    } else if (arg1 == L"--hub") {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"");
    } else if (arg1 == L"--tray") {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"--tray");
    } else if (arg1 == L"--tweaks") {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"--applet tweaks");
    } else if (arg1 == L"--shells") {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"--applet shells");
    } else if (arg1 == L"--uwp") {
        w32b::launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp");
    } else if (arg1 == L"--uwp-list") {
        attach_parent_console_if_present();
        for (const auto& c : w32b::uwp_catalog()) {
            printf("%-18s [%-16s | %-20s] %s\n",
                   c.id, w32b::uwp_kind_name(c.kind), w32b::uwp_tier_name(c.tier), c.display_name);
        }
    } else if (arg1 == L"--install") {
        attach_parent_console_if_present();
        int count = 0;
        std::wstring msg;
        w32b::install_protocol_handlers(w32b::get_exe_path(), cfg, count, msg);
        printf("%s\n", w32b::wide_to_utf8(msg).c_str());
    } else if (arg1 == L"--uninstall") {
        attach_parent_console_if_present();
        int count = 0;
        std::wstring msg;
        w32b::uninstall_protocol_handlers(count, msg);
        printf("%s\n", w32b::wide_to_utf8(msg).c_str());
    } else if (arg1 == L"--status") {
        attach_parent_console_if_present();
        auto statuses = w32b::inspect_protocol_statuses(w32b::get_exe_path());
        for (const auto& s : statuses) {
            printf("%-26s [%-12s] %s -> %s\n",
                   s.scheme.c_str(),
                   w32b::protocol_group_name(s.group),
                   s.redirected_to_bridge ? "WIN32BRIDGE" : "DEFAULT    ",
                   w32b::wide_to_utf8(s.current_command).c_str());
        }
    } else if (arg1 == L"--list") {
        attach_parent_console_if_present();
        for (const auto& r : w32b::builtin_routes()) {
            printf("%s:%-34s  %-16s  %s\n",
                   r.scheme, r.target, w32b::route_kind_name(r.kind), r.action);
        }
    } else if (arg1 == L"--test" && argc >= 3) {
        attach_parent_console_if_present();
        auto uri = w32b::parse_uri(w32b::wide_to_utf8(argv[2]));
        auto route = w32b::resolve_route(uri, &cfg);
        printf("URI:         %s\n", uri.raw.c_str());
        printf("Valid:       %s\n", uri.valid ? "yes" : "no");
        printf("Scheme:      %s\n", uri.scheme.c_str());
        printf("Target:      %s\n", uri.target.c_str());
        printf("Matched:     %s\n", route.matched ? "yes" : "no");
        printf("Kind:        %s\n", w32b::route_kind_name(route.kind));
        printf("Action:      %s\n", route.action.c_str());
        printf("Description: %s\n", route.description.c_str());
        if (route.kind == w32b::RouteKind::EdgeRedirect) {
            printf("Edge URL:    %s\n", w32b::extract_edge_redirect_url(uri).c_str());
        }
    } else if (arg1 == L"--export-reg" && argc >= 3) {
        attach_parent_console_if_present();
        bool ok = w32b::export_registry_file(argv[2], w32b::get_exe_path(), cfg, false);
        printf("%s\n", ok ? "Exported .reg file successfully." : "Failed to export .reg file.");
        rc = ok ? 0 : 1;
    } else {
        rc = dispatch_uri(arg1, cfg);
    }

    LocalFree(argv);
    return rc;
}

#endif // _WIN32
