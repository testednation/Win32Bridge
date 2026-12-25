#ifdef _WIN32

#include "w32b/win32_ui.h"

#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>

namespace w32b {

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], needed);
    return w;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string s(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], needed, nullptr, nullptr);
    return s;
}

std::wstring get_exe_path() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(sizeof(buf) / sizeof(buf[0])));
    return std::wstring(buf, len);
}

std::wstring get_exe_dir() {
    std::wstring path = get_exe_path();
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) path.resize(pos);
    return path;
}

std::wstring get_appdata_dir() {
    wchar_t buf[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf))) {
        std::wstring dir = std::wstring(buf) + L"\\Win32Bridge";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return get_exe_dir();
}

std::string get_config_path_utf8() {
    // Portable mode first: check win32bridge.ini next to executable
    std::wstring local_ini = get_exe_dir() + L"\\win32bridge.ini";
    if (GetFileAttributesW(local_ini.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return wide_to_utf8(local_ini);
    }
    std::wstring app_ini = get_appdata_dir() + L"\\win32bridge.ini";
    return wide_to_utf8(app_ini);
}

bool is_running_under_wow64() {
#if defined(_WIN64)
    return false;
#else
    static int cached = -1;
    if (cached < 0) {
        BOOL wow = FALSE;
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (k32) {
            using IsWow64Fn = BOOL(WINAPI*)(HANDLE, PBOOL);
            auto fn = reinterpret_cast<IsWow64Fn>(GetProcAddress(k32, "IsWow64Process"));
            if (fn) fn(GetCurrentProcess(), &wow);
        }
        cached = wow ? 1 : 0;
    }
    return cached == 1;
#endif
}

REGSAM native_reg_sam(REGSAM access) {
    return is_running_under_wow64() ? (access | KEY_WOW64_64KEY) : access;
}

std::wstring resolve_native_system_exe(const std::wstring& rel_system32_path) {
    wchar_t win_dir[MAX_PATH] = L"C:\\Windows";
    GetWindowsDirectoryW(win_dir, MAX_PATH);
    if (is_running_under_wow64()) {
        std::wstring sysnative = std::wstring(win_dir) + L"\\Sysnative\\" + rel_system32_path;
        if (GetFileAttributesW(sysnative.c_str()) != INVALID_FILE_ATTRIBUTES) {
            return sysnative;
        }
    }
    return std::wstring(win_dir) + L"\\System32\\" + rel_system32_path;
}

void init_dpi_and_controls() {
    // Dynamically enable Per-Monitor DPI v2 on Win10 1703+, fallback to System DPI on Win7/8
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        using SetDpiCtxFn = BOOL(WINAPI*)(HANDLE);
        auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(u32, "SetProcessDpiAwarenessContext"));
        if (fn) {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = (HANDLE)-4
            if (!fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) {
                fn(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-3)));
            }
        } else {
            using SetDpiAwareFn = BOOL(WINAPI*)();
            auto fn_old = reinterpret_cast<SetDpiAwareFn>(GetProcAddress(u32, "SetProcessDPIAware"));
            if (fn_old) fn_old();
        }
    }

    INITCOMMONCONTROLSEX icc = {};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES | ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES |
                ICC_BAR_CLASSES | ICC_STANDARD_CLASSES | ICC_LINK_CLASS;
    InitCommonControlsEx(&icc);
}

HFONT get_ui_font() {
    static HFONT s_font = nullptr;
    if (!s_font) {
        NONCLIENTMETRICSW ncm = {};
        ncm.cbSize = sizeof(ncm);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
            s_font = CreateFontIndirectW(&ncm.lfMessageFont);
        }
        if (!s_font) {
            s_font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        }
    }
    return s_font;
}

HFONT get_ui_bold_font() {
    static HFONT s_bold = nullptr;
    if (!s_bold) {
        NONCLIENTMETRICSW ncm = {};
        ncm.cbSize = sizeof(ncm);
        if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
            ncm.lfMessageFont.lfWeight = FW_SEMIBOLD;
            s_bold = CreateFontIndirectW(&ncm.lfMessageFont);
        }
        if (!s_bold) s_bold = get_ui_font();
    }
    return s_bold;
}

HFONT get_mono_font() {
    static HFONT s_mono = nullptr;
    if (!s_mono) {
        s_mono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        if (!s_mono) s_mono = static_cast<HFONT>(GetStockObject(ANSI_FIXED_FONT));
    }
    return s_mono;
}

static BOOL CALLBACK enum_apply_font(HWND child, LPARAM lp) {
    SendMessageW(child, WM_SETFONT, static_cast<WPARAM>(lp), TRUE);
    return TRUE;
}

void apply_font_to_children(HWND parent, HFONT font) {
    EnumChildWindows(parent, enum_apply_font, reinterpret_cast<LPARAM>(font));
}

int dpi_scale(HWND hwnd, int px) {
    UINT dpi = 96;
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32 && hwnd) {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(u32, "GetDpiForWindow"));
        if (fn) {
            UINT d = fn(hwnd);
            if (d >= 96) dpi = d;
        }
    } else {
        HDC dc = GetDC(hwnd);
        if (dc) {
            dpi = static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSX));
            ReleaseDC(hwnd, dc);
        }
    }
    return MulDiv(px, static_cast<int>(dpi), 96);
}

bool launch_shell_command(const std::wstring& cmdline) {
    if (cmdline.empty()) return false;

    // Split executable vs arguments carefully (supports quoted exe path)
    std::wstring exe;
    std::wstring params;
    size_t i = 0;
    while (i < cmdline.size() && iswspace(cmdline[i])) ++i;
    if (i < cmdline.size() && cmdline[i] == L'"') {
        size_t close = cmdline.find(L'"', i + 1);
        if (close != std::wstring::npos) {
            exe = cmdline.substr(i + 1, close - i - 1);
            params = cmdline.substr(close + 1);
        } else {
            exe = cmdline.substr(i + 1);
        }
    } else {
        size_t sp = cmdline.find(L' ', i);
        if (sp != std::wstring::npos) {
            exe = cmdline.substr(i, sp - i);
            params = cmdline.substr(sp + 1);
        } else {
            exe = cmdline.substr(i);
        }
    }
    while (!params.empty() && iswspace(params.front())) params.erase(params.begin());

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = exe.c_str();
    sei.lpParameters = params.empty() ? nullptr : params.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

bool launch_self_exe(const std::wstring& args) {
    std::wstring full = get_exe_path();
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = full.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

std::wstring find_sibling_exe(const std::wstring& base_name) {
    std::wstring dir = get_exe_dir();
    std::wstring stem = base_name;
    if (stem.size() > 4) {
        std::wstring tail = stem.substr(stem.size() - 4);
        for (auto& c : tail) c = static_cast<wchar_t>(towlower(c));
        if (tail == L".exe") stem.resize(stem.size() - 4);
    }

    // 1. If the running executable itself matches this stem (e.g. Win32Bridge-v2.1.0-x64.exe), reuse it!
    std::wstring self = get_exe_path();
    size_t sl = self.find_last_of(L"\\/");
    std::wstring self_file = (sl != std::wstring::npos) ? self.substr(sl + 1) : self;
    std::wstring self_low = self_file;
    std::wstring stem_low = stem;
    for (auto& c : self_low) c = static_cast<wchar_t>(towlower(c));
    for (auto& c : stem_low) c = static_cast<wchar_t>(towlower(c));
    if (self_low == stem_low + L".exe" || self_low.rfind(stem_low + L"-", 0) == 0) {
        return self;
    }

    // 2. Check exact canonical filename in exe dir
    std::wstring exact = dir + L"\\" + stem + L".exe";
    if (GetFileAttributesW(exact.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return exact;
    }

    // 3. Scan for versioned filename in exe dir (e.g. Win32Bridge-v2.1.0-x64.exe or msdispatch-v2.1.0-x64.exe)
    std::wstring pattern = dir + L"\\" + stem + L"-*.exe";
    WIN32_FIND_DATAW fd = {};
    HANDLE hf = FindFirstFileW(pattern.c_str(), &fd);
    if (hf != INVALID_HANDLE_VALUE) {
        std::wstring found = dir + L"\\" + fd.cFileName;
        FindClose(hf);
        return found;
    }
    return exact;
}

bool launch_sibling_exe(const std::wstring& exe_name, const std::wstring& args) {
    std::wstring full = find_sibling_exe(exe_name);
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = full.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

HICON get_app_icon(HINSTANCE hInst, bool small_icon) {
    HINSTANCE mod = hInst ? hInst : GetModuleHandleW(nullptr);
    int cx = GetSystemMetrics(small_icon ? SM_CXSMICON : SM_CXICON);
    int cy = GetSystemMetrics(small_icon ? SM_CYSMICON : SM_CYICON);
    HICON h = static_cast<HICON>(LoadImageW(mod, MAKEINTRESOURCEW(101), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR));
    if (!h) h = LoadIconW(nullptr, IDI_APPLICATION);
    return h;
}

void apply_app_icon(HINSTANCE hInst, HWND hwnd) {
    if (!hwnd) return;
    HICON big_ic = get_app_icon(hInst, false);
    HICON sm_ic  = get_app_icon(hInst, true);
    if (big_ic) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big_ic));
    if (sm_ic)  SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(sm_ic));
}

bool launch_default_browser(const std::wstring& url, const std::wstring& custom_browser) {
    if (url.empty()) return false;
    if (!custom_browser.empty()) {
        SHELLEXECUTEINFOW sei = {};
        sei.cbSize = sizeof(sei);
        sei.lpVerb = L"open";
        sei.lpFile = custom_browser.c_str();
        sei.lpParameters = url.c_str();
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei)) return true;
    }

    // Standard https shell association opens the user's real default Win32 browser
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"open";
    sei.lpFile = url.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

void position_bottom_right_flyout(HWND hwnd, int width, int height) {
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int margin = dpi_scale(hwnd, 10);
    int x = wa.right - width - margin;
    int y = wa.bottom - height - margin;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
}

void center_window(HWND hwnd) {
    RECT wr = {};
    GetWindowRect(hwnd, &wr);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    RECT wa = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.left + ((wa.right - wa.left) - w) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

bool copy_text_to_clipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!hg) {
        CloseClipboard();
        return false;
    }
    void* dst = GlobalLock(hg);
    if (dst) {
        memcpy(dst, text.c_str(), bytes);
        GlobalUnlock(hg);
    }
    SetClipboardData(CF_UNICODETEXT, hg);
    CloseClipboard();
    return true;
}

bool run_hidden_command_capture(const std::wstring& cmdline, std::string& out_text, DWORD timeout_ms) {
    out_text.clear();
    SECURITY_ATTRIBUTES sa = {};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) return false;
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};
    std::wstring mutable_cmd = cmdline;
    BOOL ok = CreateProcessW(nullptr, &mutable_cmd[0], nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(write_pipe);
    if (!ok) {
        CloseHandle(read_pipe);
        return false;
    }

    char buf[4096];
    DWORD bytes_read = 0;
    DWORD start_tick = GetTickCount();
    while (true) {
        DWORD avail = 0;
        if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            if (ReadFile(read_pipe, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
                out_text.append(buf, bytes_read);
            }
        } else {
            DWORD wait_rc = WaitForSingleObject(pi.hProcess, 40);
            if (wait_rc == WAIT_OBJECT_0) {
                while (ReadFile(read_pipe, buf, sizeof(buf), &bytes_read, nullptr) && bytes_read > 0) {
                    out_text.append(buf, bytes_read);
                }
                break;
            }
            if (GetTickCount() - start_tick > timeout_ms) {
                TerminateProcess(pi.hProcess, 1);
                out_text += "\r\n[Timed out]\r\n";
                break;
            }
        }
    }

    CloseHandle(read_pipe);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

void lv_add_column(HWND lv, int idx, const wchar_t* title, int width) {
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.pszText = const_cast<wchar_t*>(title);
    col.cx = width;
    col.iSubItem = idx;
    ListView_InsertColumn(lv, idx, &col);
}

int lv_add_row(HWND lv, const std::vector<std::wstring>& cols, LPARAM lparam) {
    if (cols.empty()) return -1;
    LVITEMW item = {};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = ListView_GetItemCount(lv);
    item.pszText = const_cast<wchar_t*>(cols[0].c_str());
    item.lParam = lparam;
    int idx = ListView_InsertItem(lv, &item);
    for (size_t c = 1; c < cols.size(); ++c) {
        ListView_SetItemText(lv, idx, static_cast<int>(c), const_cast<wchar_t*>(cols[c].c_str()));
    }
    return idx;
}

HWND create_tooltip(HINSTANCE hInst, HWND parent) {
    HWND tip = CreateWindowExW(
        WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX | TTS_BALLOON,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        parent, nullptr, hInst, nullptr);
    if (tip) {
        SetWindowPos(tip, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        // Wrap multi-line beginner explanations cleanly at 340px
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 340);
        // Fast appearance (250ms), long read duration (18s)
        SendMessageW(tip, TTM_SETDELAYTIME, TTDT_INITIAL, MAKELPARAM(250, 0));
        SendMessageW(tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAKELPARAM(18000, 0));
        SendMessageW(tip, TTM_SETDELAYTIME, TTDT_RESHOW,  MAKELPARAM(120, 0));
    }
    return tip;
}

void add_tooltip(HWND tip, HWND parent, HWND ctrl, const wchar_t* text) {
    if (!tip || !ctrl || !text || !text[0]) return;
    TOOLINFOW ti = {};
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = parent;
    ti.uId = reinterpret_cast<UINT_PTR>(ctrl);
    ti.lpszText = const_cast<wchar_t*>(text);
    SendMessageW(tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
}

ULONGLONG get_tick_ms64() {
    static int resolved = 0;
    using GetTick64Fn = ULONGLONG(WINAPI*)();
    static GetTick64Fn fn = nullptr;
    if (!resolved) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (k32) fn = reinterpret_cast<GetTick64Fn>(GetProcAddress(k32, "GetTickCount64"));
        resolved = 1;
    }
    if (fn) return fn();
    return static_cast<ULONGLONG>(GetTickCount());
}

bool reg_delete_tree_compat(HKEY root, const wchar_t* subkey) {
    if (!root || !subkey || !subkey[0]) return false;
    HMODULE adv = GetModuleHandleW(L"advapi32.dll");
    if (adv) {
        using RegDelTreeFn = LSTATUS(WINAPI*)(HKEY, LPCWSTR);
        auto fn = reinterpret_cast<RegDelTreeFn>(GetProcAddress(adv, "RegDeleteTreeW"));
        if (fn) return fn(root, subkey) == ERROR_SUCCESS;
    }
    return SHDeleteKeyW(root, subkey) == ERROR_SUCCESS;
}

bool is_dark_theme_active(const std::string& theme_mode) {
    if (theme_mode == "dark") return true;
    if (theme_mode == "light" || theme_mode == "classic") return false;
    // "auto": inspect Windows 10/11 AppsUseLightTheme
    HKEY hk = nullptr;
    DWORD light = 1;
    DWORD cb = sizeof(light);
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &hk) == ERROR_SUCCESS) {
        RegQueryValueExW(hk, L"AppsUseLightTheme", nullptr, nullptr, reinterpret_cast<LPBYTE>(&light), &cb);
        RegCloseKey(hk);
    }
    return light == 0;
}

static BOOL CALLBACK enum_clear_uxtheme(HWND child, LPARAM lp) {
    using SetWinThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    auto fn = reinterpret_cast<SetWinThemeFn>(lp);
    if (fn) fn(child, L"", L"");
    return TRUE;
}

void apply_window_theme(HWND hwnd, const std::string& theme_mode) {
    if (!hwnd) return;
    if (theme_mode == "classic") {
        HMODULE ux = LoadLibraryW(L"uxtheme.dll");
        if (ux) {
            using SetWinThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
            auto fn = reinterpret_cast<SetWinThemeFn>(GetProcAddress(ux, "SetWindowTheme"));
            if (fn) {
                fn(hwnd, L"", L"");
                EnumChildWindows(hwnd, enum_clear_uxtheme, reinterpret_cast<LPARAM>(fn));
            }
            FreeLibrary(ux);
        }
        return;
    }

    BOOL dark = is_dark_theme_active(theme_mode) ? TRUE : FALSE;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        using DwmSetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        auto fn = reinterpret_cast<DwmSetAttrFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
        if (fn) {
            // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 20H1+/Win11), 19 = Win10 1903
            if (FAILED(fn(hwnd, 20, &dark, sizeof(dark)))) {
                fn(hwnd, 19, &dark, sizeof(dark));
            }
        }
        FreeLibrary(dwm);
    }
}

static std::string escape_line_utf8(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (char c : in) {
        if (c == '\\') out += "\\\\";
        else if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out.push_back(c);
    }
    return out;
}

static std::string unescape_line_utf8(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '\\' && i + 1 < in.size()) {
            char n = in[++i];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == '\\') out.push_back('\\');
            else out.push_back(n);
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

std::vector<ClipboardEntry> load_clipboard_history() {
    std::vector<ClipboardEntry> out;
    std::wstring path = get_appdata_dir() + L"\\clipboard_history.txt";
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return out;
    DWORD sz = GetFileSize(hf, nullptr);
    if (sz > 0 && sz < 4 * 1024 * 1024) {
        std::string raw(sz, '\0');
        DWORD read_bytes = 0;
        if (ReadFile(hf, &raw[0], sz, &read_bytes, nullptr)) {
            raw.resize(read_bytes);
            size_t pos = 0;
            while (pos < raw.size()) {
                size_t nl = raw.find('\n', pos);
                std::string line = (nl == std::string::npos) ? raw.substr(pos) : raw.substr(pos, nl - pos);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.size() >= 2 && line[1] == '|') {
                    ClipboardEntry e;
                    e.pinned = (line[0] == 'P');
                    e.text = utf8_to_wide(unescape_line_utf8(line.substr(2)));
                    if (!e.text.empty()) out.push_back(std::move(e));
                }
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }
        }
    }
    CloseHandle(hf);
    return out;
}

bool save_clipboard_history(const std::vector<ClipboardEntry>& entries) {
    std::wstring path = get_appdata_dir() + L"\\clipboard_history.txt";
    std::string buf;
    for (const auto& e : entries) {
        if (e.text.empty()) continue;
        buf.push_back(e.pinned ? 'P' : 'N');
        buf.push_back('|');
        buf += escape_line_utf8(wide_to_utf8(e.text));
        buf.push_back('\n');
    }
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = buf.empty() ? TRUE : WriteFile(hf, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr);
    CloseHandle(hf);
    return ok != FALSE;
}

bool append_clipboard_history(const std::wstring& text, int max_items) {
    if (text.empty()) return false;
    if (max_items < 5) max_items = 5;
    if (max_items > 200) max_items = 200;
    auto entries = load_clipboard_history();
    bool was_pinned = false;
    for (auto it = entries.begin(); it != entries.end(); ) {
        if (it->text == text) {
            was_pinned = was_pinned || it->pinned;
            it = entries.erase(it);
        } else {
            ++it;
        }
    }
    ClipboardEntry ne;
    ne.pinned = was_pinned;
    ne.text = text;
    entries.insert(entries.begin(), std::move(ne));

    // Trim oldest unpinned items beyond max_items
    while (static_cast<int>(entries.size()) > max_items) {
        int remove_idx = -1;
        for (int i = static_cast<int>(entries.size()) - 1; i >= 0; --i) {
            if (!entries[static_cast<size_t>(i)].pinned) {
                remove_idx = i;
                break;
            }
        }
        if (remove_idx < 0) break;
        entries.erase(entries.begin() + remove_idx);
    }
    return save_clipboard_history(entries);
}

bool append_notification_log(const std::wstring& title, const std::wstring& body) {
    std::wstring path = get_appdata_dir() + L"\\notifications.log";
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t ts[32] = {};
    swprintf(ts, 32, L"[%02u:%02u:%02u] ", st.wHour, st.wMinute, st.wSecond);
    std::wstring line = std::wstring(ts) + title + L": " + body;
    auto items = load_notification_log();
    items.insert(items.begin(), line);
    if (items.size() > 60) items.resize(60);

    std::string buf;
    for (const auto& it : items) {
        buf += escape_line_utf8(wide_to_utf8(it)) + "\n";
    }
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(hf, buf.data(), static_cast<DWORD>(buf.size()), &written, nullptr);
    CloseHandle(hf);
    return ok != FALSE;
}

std::vector<std::wstring> load_notification_log() {
    std::vector<std::wstring> out;
    std::wstring path = get_appdata_dir() + L"\\notifications.log";
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return out;
    DWORD sz = GetFileSize(hf, nullptr);
    if (sz > 0 && sz < 1024 * 1024) {
        std::string raw(sz, '\0');
        DWORD read_bytes = 0;
        if (ReadFile(hf, &raw[0], sz, &read_bytes, nullptr)) {
            raw.resize(read_bytes);
            size_t pos = 0;
            while (pos < raw.size()) {
                size_t nl = raw.find('\n', pos);
                std::string line = (nl == std::string::npos) ? raw.substr(pos) : raw.substr(pos, nl - pos);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!line.empty()) out.push_back(utf8_to_wide(unescape_line_utf8(line)));
                if (nl == std::string::npos) break;
                pos = nl + 1;
            }
        }
    }
    CloseHandle(hf);
    return out;
}

bool clear_notification_log() {
    std::wstring path = get_appdata_dir() + L"\\notifications.log";
    DeleteFileW(path.c_str());
    return true;
}

int run_window_loop(HWND hwnd) {
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

} // namespace w32b

#endif // _WIN32
