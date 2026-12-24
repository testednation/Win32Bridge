#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <string>

namespace w32b {

int dispatch_applet_by_id(HINSTANCE hInst, const std::string& applet_id, const std::wstring& uri) {
    std::string id = to_lower_ascii(applet_id);
    if (id.empty() || id == "hub")              return run_hub_window(hInst);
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
    if (id == "shells")                         return run_applet_tweaks_shells(hInst, uri, 1);
    if (id == "defaultapps")                    return run_applet_default_apps(hInst, uri);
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
    return run_hub_window(hInst);
}

} // namespace w32b

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    w32b::init_dpi_and_controls();
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::string applet_id = "hub";
    std::wstring uri;

    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring a = argv[i];
            if (a == L"--tray") {
                applet_id = "tray";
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

    int rc = w32b::dispatch_applet_by_id(hInst, applet_id, uri);

    if (SUCCEEDED(hr_com)) CoUninitialize();
    return rc;
}

#endif // _WIN32
