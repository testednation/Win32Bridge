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
// Shared Modern WinUI 3 / Fluent Win32 Design System (Zero External Deps)
// ============================================================================
constexpr int kProHeaderH     = 58;
constexpr int kCompactHeaderH = 38;

constexpr COLORREF kColNavy        = RGB(22, 34, 56);
constexpr COLORREF kColNavyHover   = RGB(36, 54, 86);
constexpr COLORREF kColGold        = RGB(0, 120, 212);  // Fluent Windows 11 Cobalt Blue accent
constexpr COLORREF kColCanvas      = RGB(243, 245, 249);// Fluent Mica Light canvas
constexpr COLORREF kColSurface     = RGB(255, 255, 255);// Elevated card surface
constexpr COLORREF kColFooter      = RGB(236, 240, 246);
constexpr COLORREF kColBorder      = RGB(222, 228, 236);
constexpr COLORREF kColTextPrimary = RGB(24, 28, 36);
constexpr COLORREF kColTextMuted   = RGB(95, 106, 122);

struct FluentPalette {
    bool dark = false;
    COLORREF bg;            // Flyout / window Mica canvas
    COLORREF card;          // Elevated card surface
    COLORREF card_hover;    // Hovered card / subtle pill fill
    COLORREF card_pressed;  // Pressed fill
    COLORREF border;        // Subtle 1px hairline border
    COLORREF border_strong; // Bottom elevation stroke / outer flyout border
    COLORREF accent;        // WinUI 3 Cobalt Blue (#0067C0 light / #60CDFF dark)
    COLORREF accent_hover;
    COLORREF accent_text;   // Text on accent fill
    COLORREF text;          // Primary text
    COLORREF text_muted;    // Secondary caption text
    COLORREF track_bg;      // Slider / switch inactive track
    COLORREF input_bg;      // Search box / edit surface
};

FluentPalette get_fluent_palette(bool dark);

enum class FluentBtnStyle {
    Standard,   // Elevated rounded white/dark card button with 1px hairline
    Accent,     // Solid WinUI 3 Cobalt Blue primary action button
    Subtle,     // Borderless transparent pill (illuminates on press/focus)
    ToggleTile, // Windows 11 Quick Settings rounded tile (glyph + label, active/inactive)
    ListCard,   // Wide rounded card with bold title + muted subtitle
};

HBRUSH get_canvas_brush();
HBRUSH get_surface_brush();
HFONT get_header_title_font();
HFONT get_header_sub_font();
HFONT get_section_font();
HFONT get_fluent_font(int px_height, int weight = FW_NORMAL);

// Professional typeface resolver (Segoe UI Variable Display/Text -> Segoe UI -> Inter -> Tahoma)
const wchar_t* get_pro_ui_font_face(bool display_size = false);
const wchar_t* get_pro_mono_font_face();

// Pure-GDI Vector Icon Library (zero external DLLs, crisp on WinXP SP3 through Win11 + Wine)
enum class FluentIcon {
    Wifi,
    Sound,
    Display,
    Update,
    Privacy,
    Bluetooth,
    Apps,
    DefaultApps,
    Tweaks,
    Shells,
    Project,
    ScreenClip,
    Perf,
    Clipboard,
    Desktops,
    Emoji,
    Power,
    Rescue,
    Defender,
    Clock,
    Store,
    Photos,
    DiskSpace,
    Search,
    Recorder,
    Camera,
    Users,
    ControlPanel,
    TrashClean,
    CheckShield,
    GridTools,
    Sliders,
};

void draw_fluent_icon(HDC dc, RECT box, FluentIcon icon, COLORREF color, int stroke = 2);
void draw_fluent_icon_badge(HDC dc, RECT box, FluentIcon icon, COLORREF accent, int radius = 10);

// Apply Win11 DWM rounded corners (DWMWCP_ROUND) + dark titlebar + optional popup round region (XP-safe)
void apply_winui3_window_frame(HWND hwnd, bool dark, bool borderless_popup = false);

// Pure-GDI WinUI 3 Fluent building blocks
void draw_fluent_card(HDC dc, RECT r, const FluentPalette& p, int radius = 10, bool filled_accent = false);
void draw_fluent_flyout_bg(HDC dc, HWND hwnd, const FluentPalette& p);
void draw_fluent_button(const DRAWITEMSTRUCT* dis, FluentBtnStyle style, bool dark,
                        bool active_state = false, const wchar_t* glyph = nullptr,
                        const wchar_t* sublabel = nullptr);
void draw_fluent_slider(HDC dc, RECT r, int value, int min_v, int max_v, bool dark,
                        const wchar_t* icon_glyph, const wchar_t* label, const wchar_t* val_text);
void draw_fluent_toggle_switch(HDC dc, RECT r, bool on, bool dark, const wchar_t* label);

// Apply modern Explorer visual style + double-buffering to any ListView (XP-safe)
void style_modern_listview(HWND lv, bool classic_mode = false);

// Draw a crisp rounded WinUI 3 / Fluent button (for header pills, primary actions, and flat-modern tiles)
void draw_pro_button(const DRAWITEMSTRUCT* dis, COLORREF fill, COLORREF border,
                     COLORREF text_col, int radius = 8, HFONT font = nullptr,
                     COLORREF left_accent = CLR_INVALID);

// Install unified Fluent header banner, icon, Mica canvas, Win11 rounded corners, and Explorer ListView styling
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
