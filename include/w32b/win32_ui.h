#pragma once

#ifdef _WIN32

#include <windows.h>
#include <commctrl.h>
#include <string>
#include <vector>

namespace w32b {

// UTF-8 <-> UTF-16 conversions (Win32 native)
std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& w);

// Directory containing the current executable (without trailing slash)
std::wstring get_exe_dir();
std::wstring get_exe_path();
std::wstring get_appdata_dir();
std::string get_config_path_utf8();

// 32-bit / WOW64 helpers so 32-bit builds work seamlessly on both pure 32-bit Windows and 64-bit Windows
bool is_running_under_wow64();
REGSAM native_reg_sam(REGSAM access);
std::wstring resolve_native_system_exe(const std::wstring& rel_system32_path);

// Enable Per-Monitor DPI Awareness dynamically (safe on Win7/8/10/11)
void init_dpi_and_controls();

// Shared system UI font (Segoe UI from SPI_GETNONCLIENTMETRICS)
HFONT get_ui_font();
HFONT get_ui_bold_font();
HFONT get_mono_font();

// Apply standard UI font to all child controls of a parent window
void apply_font_to_children(HWND parent, HFONT font);

// DPI scaling helper for 96-DPI base coordinates
int dpi_scale(HWND hwnd, int px);

// Launch a classic Win32 command line (e.g. "control.exe ncpa.cpl" or "explorer.exe shell:::{...}")
bool launch_shell_command(const std::wstring& cmdline);

// Launch the current executable itself (works even when renamed with a version suffix like Win32Bridge-v2.1.0-x64.exe)
bool launch_self_exe(const std::wstring& args);

// Resolve a sibling executable by base prefix (e.g. "Win32Bridge" or "msdispatch"), supporting both
// canonical ("Win32Bridge.exe") and versioned ("Win32Bridge-v2.1.0-x64.exe") filenames
std::wstring find_sibling_exe(const std::wstring& base_name);

// Launch a sibling executable (e.g. Win32Bridge.exe or msdispatch.exe) with arguments
bool launch_sibling_exe(const std::wstring& exe_name, const std::wstring& args);

// Embedded application icon (resource ID 101)
HICON get_app_icon(HINSTANCE hInst, bool small_icon = false);
void apply_app_icon(HINSTANCE hInst, HWND hwnd);

// ============================================================================
// Shared Professional Win32 Design System (Zero External Dependencies)
// ============================================================================
constexpr int kProHeaderH     = 58;
constexpr int kCompactHeaderH = 38;

constexpr COLORREF kColNavy        = RGB(19, 41, 75);
constexpr COLORREF kColNavyHover   = RGB(32, 63, 110);
constexpr COLORREF kColGold        = RGB(218, 168, 54);
constexpr COLORREF kColCanvas      = RGB(244, 247, 251);
constexpr COLORREF kColSurface     = RGB(255, 255, 255);
constexpr COLORREF kColFooter      = RGB(234, 239, 246);
constexpr COLORREF kColBorder      = RGB(206, 217, 232);
constexpr COLORREF kColTextPrimary = RGB(22, 32, 48);
constexpr COLORREF kColTextMuted   = RGB(86, 100, 120);

HBRUSH get_canvas_brush();
HBRUSH get_surface_brush();
HFONT get_header_title_font();
HFONT get_header_sub_font();
HFONT get_section_font();

// Apply modern Explorer visual style + double-buffering to any ListView (XP-safe)
void style_modern_listview(HWND lv, bool classic_mode = false);

// Draw a crisp rounded professional button (for header pills, primary actions, and flat-modern tiles)
void draw_pro_button(const DRAWITEMSTRUCT* dis, COLORREF fill, COLORREF border,
                     COLORREF text_col, int radius = 8, HFONT font = nullptr,
                     COLORREF left_accent = CLR_INVALID);

// Install unified Navy+Gold header banner, icon, cool-alabaster canvas, and Explorer ListView styling
// onto any Win32Bridge applet, flyout, or inbox app window (shifts direct child controls down cleanly).
void install_pro_chrome(HWND hwnd, HINSTANCE hInst,
                        const wchar_t* title, const wchar_t* subtitle,
                        bool compact_flyout = false);

// Resolve user's real default Win32 web browser (skipping Edge if another is available,
// or respecting custom_browser override) and open an http(s) URL.
bool launch_default_browser(const std::wstring& url, const std::wstring& custom_browser = L"");

// Anchor a flyout window cleanly at the bottom-right above the taskbar work area
void position_bottom_right_flyout(HWND hwnd, int width, int height);

// Center a standard dialog/window on the primary work area
void center_window(HWND hwnd);

// Copy Unicode text to the Windows clipboard
bool copy_text_to_clipboard(HWND owner, const std::wstring& text);

// Run a console command hidden and capture combined stdout/stderr into a string
bool run_hidden_command_capture(const std::wstring& cmdline, std::string& out_text, DWORD timeout_ms = 30000);

// ListView helpers
void lv_add_column(HWND lv, int idx, const wchar_t* title, int width);
int lv_add_row(HWND lv, const std::vector<std::wstring>& cols, LPARAM lparam = 0);

// Native Win32 beginner-friendly multi-line tooltip helpers (TOOLTIPS_CLASSW)
HWND create_tooltip(HINSTANCE hInst, HWND parent);
void add_tooltip(HWND tip, HWND parent, HWND ctrl, const wchar_t* text);

// Windows XP SP3 compatibility shims (zero Vista+ static imports)
ULONGLONG get_tick_ms64();
bool reg_delete_tree_compat(HKEY root, const wchar_t* subkey);

// Theme Engine (auto / light / dark / classic)
bool is_dark_theme_active(const std::string& theme_mode);
void apply_window_theme(HWND hwnd, const std::string& theme_mode);

// Persistent Win32 Clipboard History storage (%APPDATA%\Win32Bridge\clipboard_history.txt)
struct ClipboardEntry {
    bool pinned = false;
    std::wstring text;
};
std::vector<ClipboardEntry> load_clipboard_history();
bool save_clipboard_history(const std::vector<ClipboardEntry>& entries);
bool append_clipboard_history(const std::wstring& text, int max_items = 50);

// Persistent Notification Toast Log (%APPDATA%\Win32Bridge\notifications.log)
bool append_notification_log(const std::wstring& title, const std::wstring& body);
std::vector<std::wstring> load_notification_log();
bool clear_notification_log();

// Standard Win32 message loop for a standalone applet window
int run_window_loop(HWND hwnd);

} // namespace w32b

#endif // _WIN32
