#pragma once

#ifdef _WIN32

#include "w32b/profile.h"

#include <windows.h>
#include <string>

namespace w32b {

// Entry points for every built-in Win32 applet, shell flyout, and inbox app replacement.
// Each returns an exit code after running its own Win32 message loop.

// Main Control Center Hub & Resident Taskbar Tray Companion
int run_hub_window(HINSTANCE hInst, int force_mode = -1);
int run_tray_companion(HINSTANCE hInst);

// Shared native Win32 Wi-Fi WPA2/WPA3/Open passphrase & profile creator modal dialog
bool prompt_wifi_profile_dialog(HINSTANCE hInst, HWND parent,
                                const std::wstring& default_ssid,
                                bool default_secured,
                                bool default_wpa3,
                                std::wstring& out_ssid,
                                std::wstring& out_passphrase,
                                int& out_sec_type, // 0=Open, 1=WPA2-PSK, 2=WPA3-SAE
                                bool& out_auto_connect,
                                bool& out_hidden);

// Settings Gap-Fill Applets (src/applets/)
int run_applet_wifi(HINSTANCE hInst, const std::wstring& uri);
int run_applet_sound(HINSTANCE hInst, const std::wstring& uri);
int run_applet_display(HINSTANCE hInst, const std::wstring& uri);
int run_applet_update(HINSTANCE hInst, const std::wstring& uri);
int run_applet_privacy(HINSTANCE hInst, const std::wstring& uri);
int run_applet_bluetooth_apps(HINSTANCE hInst, const std::wstring& uri, int initial_tab);
int run_applet_uwp_manager(HINSTANCE hInst, const std::wstring& uri);
int run_applet_tweaks_shells(HINSTANCE hInst, const std::wstring& uri, int initial_tab);
int run_applet_default_apps(HINSTANCE hInst, const std::wstring& uri);

// Classic Shell Tweaks registry helpers (used by Tweaks applet & portable .w32b profiles)
ShellTweakState read_shell_tweaks_from_registry();
void apply_shell_tweaks_to_registry(const ShellTweakState& tw);

// Native Shell Flyouts (src/flyouts/)
int run_flyout_network(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_quickcontrols(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_projection(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_screenclip(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_emoji(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_clipboard(HINSTANCE hInst, const std::wstring& uri);
int run_flyout_desktops(HINSTANCE hInst, const std::wstring& uri);

// Inbox App Replacements (src/apps/)
int run_app_defender(HINSTANCE hInst, const std::wstring& uri);
int run_app_clock(HINSTANCE hInst, const std::wstring& uri);
int run_app_store(HINSTANCE hInst, const std::wstring& uri);
int run_app_photos(HINSTANCE hInst, const std::wstring& uri);
int run_app_search(HINSTANCE hInst, const std::wstring& uri);
int run_app_recorder(HINSTANCE hInst, const std::wstring& uri);
int run_app_camera(HINSTANCE hInst, const std::wstring& uri);

// Dispatch by applet ID string (e.g. "wifi", "sound", "flyout-clip", "shells", "clipboard")
int dispatch_applet_by_id(HINSTANCE hInst, const std::string& applet_id, const std::wstring& uri);

} // namespace w32b

#endif // _WIN32
