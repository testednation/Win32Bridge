#pragma once

#ifdef _WIN32

#include <windows.h>
#include <string>

namespace w32b {

// Entry points for every built-in Win32 applet, shell flyout, and inbox app replacement.
// Each returns an exit code after running its own Win32 message loop.

// Main Control Center Hub
int run_hub_window(HINSTANCE hInst);

// Settings Gap-Fill Applets (src/applets/)
int run_applet_wifi(HINSTANCE hInst, const std::wstring& uri);
int run_applet_sound(HINSTANCE hInst, const std::wstring& uri);
int run_applet_display(HINSTANCE hInst, const std::wstring& uri);
int run_applet_update(HINSTANCE hInst, const std::wstring& uri);
int run_applet_privacy(HINSTANCE hInst, const std::wstring& uri);
int run_applet_bluetooth_apps(HINSTANCE hInst, const std::wstring& uri, int initial_tab);

// Native Shell Flyouts (src/flyouts/)
int run_flyout_network(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_quickcontrols(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_projection(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_screenclip(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_emoji(HINSTANCE hInst, const std::wstring& uri);

// Inbox App Replacements (src/apps/)
int run_app_defender(HINSTANCE hInst, const std::wstring& uri);
int run_app_clock(HINSTANCE hInst, const std::wstring& uri);
int run_app_store(HINSTANCE hInst, const std::wstring& uri);
int run_app_photos(HINSTANCE hInst, const std::wstring& uri);
int run_app_search(HINSTANCE hInst, const std::wstring& uri);

// Dispatch by applet ID string (e.g. "wifi", "sound", "flyout-clip", "defender", "hub")
int dispatch_applet_by_id(HINSTANCE hInst, const std::string& applet_id, const std::wstring& uri);

} // namespace w32b

#endif // _WIN32
