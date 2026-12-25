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
int run_applet_perf_net(HINSTANCE hInst, const std::wstring& uri, int initial_tab);
int run_applet_rescue(HINSTANCE hInst, const std::wstring& uri, int initial_tab);
int run_applet_powertools(HINSTANCE hInst, const std::wstring& uri, int initial_tab);

// Classic Shell Tweaks, Perf/GPU, Update Policy, Context Verbs & Snapshot helpers
ShellTweakState read_shell_tweaks_from_registry();
void apply_shell_tweaks_to_registry(const ShellTweakState& tw);
void read_perf_tweaks_from_registry(ShellTweakState& tw);
void apply_perf_tweaks_to_registry(const ShellTweakState& tw, bool* out_needs_reboot = nullptr, bool* out_need_admin = nullptr);
void read_update_policy_from_registry(ShellTweakState& tw);
void apply_update_policy_to_registry(const ShellTweakState& tw, bool* out_need_admin = nullptr);
void read_context_verbs_from_registry(ShellTweakState& tw);
void apply_context_verbs_to_registry(const ShellTweakState& tw, bool* out_need_admin = nullptr);
std::string get_snapshots_dir_utf8();
void create_auto_safety_snapshot(const std::string& label);
bool create_windows_restore_point(const std::wstring& description, std::wstring& out_msg);
int apply_portable_profile_cli(const std::wstring& profile_path, bool silent);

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
