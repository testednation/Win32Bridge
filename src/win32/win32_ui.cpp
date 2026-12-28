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

static int CALLBACK check_font_exists_cb(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) {
    *reinterpret_cast<bool*>(lp) = true;
    return 0;
}

static bool font_family_installed(const wchar_t* face) {
    if (!face || !face[0]) return false;
    HDC dc = GetDC(nullptr);
    if (!dc) return false;
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    bool found = false;
    EnumFontFamiliesExW(dc, &lf, check_font_exists_cb, reinterpret_cast<LPARAM>(&found), 0);
    ReleaseDC(nullptr, dc);
    return found;
}

const wchar_t* get_pro_ui_font_face(bool display_size) {
    static const wchar_t* s_disp = nullptr;
    static const wchar_t* s_text = nullptr;
    if (!s_disp) {
        static const wchar_t* kDispCandidates[] = {
            L"Segoe UI Variable Display",
            L"Segoe UI",
            L"Inter",
            L"IBM Plex Sans",
            L"Noto Sans",
            L"DejaVu Sans",
            L"Tahoma"
        };
        s_disp = L"Segoe UI";
        for (const wchar_t* cand : kDispCandidates) {
            if (font_family_installed(cand)) { s_disp = cand; break; }
        }
    }
    if (!s_text) {
        static const wchar_t* kTextCandidates[] = {
            L"Segoe UI Variable Text",
            L"Segoe UI",
            L"Inter",
            L"IBM Plex Sans",
            L"Noto Sans",
            L"DejaVu Sans",
            L"Tahoma"
        };
        s_text = L"Segoe UI";
        for (const wchar_t* cand : kTextCandidates) {
            if (font_family_installed(cand)) { s_text = cand; break; }
        }
    }
    return display_size ? s_disp : s_text;
}

const wchar_t* get_pro_mono_font_face() {
    static const wchar_t* s_mono = nullptr;
    if (!s_mono) {
        static const wchar_t* kMonoCandidates[] = {
            L"Cascadia Mono",
            L"Consolas",
            L"JetBrains Mono",
            L"DejaVu Sans Mono",
            L"Liberation Mono",
            L"Courier New"
        };
        s_mono = L"Consolas";
        for (const wchar_t* cand : kMonoCandidates) {
            if (font_family_installed(cand)) { s_mono = cand; break; }
        }
    }
    return s_mono;
}

HFONT get_ui_font() {
    return get_fluent_font(13, FW_NORMAL);
}

HFONT get_ui_bold_font() {
    return get_fluent_font(13, FW_SEMIBOLD);
}

HFONT get_mono_font() {
    static HFONT s_mono = nullptr;
    if (!s_mono) {
        s_mono = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, get_pro_mono_font_face());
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

    bool dark = is_dark_theme_active(theme_mode);
    apply_winui3_window_frame(hwnd, dark, false);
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

FluentPalette get_fluent_palette(bool dark) {
    FluentPalette p;
    p.dark = dark;
    if (dark) {
        p.bg            = RGB(32, 32, 32);    // WinUI 3 Dark Mica
        p.card          = RGB(45, 45, 45);    // Elevated Dark Card
        p.card_hover    = RGB(56, 56, 56);
        p.card_pressed  = RGB(39, 39, 39);
        p.border        = RGB(64, 64, 64);
        p.border_strong = RGB(82, 82, 82);
        p.accent        = RGB(96, 205, 255);  // WinUI 3 Dark Accent Blue
        p.accent_hover  = RGB(122, 215, 255);
        p.accent_text   = RGB(12, 18, 26);
        p.text          = RGB(244, 244, 244);
        p.text_muted    = RGB(178, 184, 194);
        p.track_bg      = RGB(74, 74, 74);
        p.input_bg      = RGB(50, 50, 50);
    } else {
        p.bg            = RGB(243, 244, 248); // WinUI 3 Light Mica / Acrylic
        p.card          = RGB(255, 255, 255); // Crisp Elevated Card
        p.card_hover    = RGB(246, 248, 252);
        p.card_pressed  = RGB(236, 240, 247);
        p.border        = RGB(224, 228, 236);
        p.border_strong = RGB(198, 206, 218);
        p.accent        = RGB(0, 103, 192);   // WinUI 3 Light Accent Cobalt (#0067C0)
        p.accent_hover  = RGB(0, 120, 212);
        p.accent_text   = RGB(255, 255, 255);
        p.text          = RGB(24, 28, 34);
        p.text_muted    = RGB(94, 104, 118);
        p.track_bg      = RGB(204, 211, 222);
        p.input_bg      = RGB(255, 255, 255);
    }
    return p;
}

HBRUSH get_canvas_brush() {
    static HBRUSH s_br = CreateSolidBrush(kColCanvas);
    return s_br;
}

HBRUSH get_surface_brush() {
    static HBRUSH s_br = CreateSolidBrush(kColSurface);
    return s_br;
}

HFONT get_fluent_font(int px_height, int weight) {
    struct CachedFont { int px; int wt; HFONT hf; };
    static CachedFont cache[32] = {};
    static int count = 0;
    for (int i = 0; i < count; ++i) {
        if (cache[i].px == px_height && cache[i].wt == weight) return cache[i].hf;
    }
    const wchar_t* face = get_pro_ui_font_face(px_height >= 17);
    HFONT f = CreateFontW(-px_height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, face);
    if (!f) f = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    if (count < 32) {
        cache[count++] = {px_height, weight, f};
    }
    return f;
}

HFONT get_header_title_font() {
    return get_fluent_font(19, FW_SEMIBOLD);
}

HFONT get_header_sub_font() {
    return get_fluent_font(12, FW_NORMAL);
}

HFONT get_section_font() {
    return get_fluent_font(13, FW_SEMIBOLD);
}

static COLORREF blend_color_with_white(COLORREF c, int white_pct) {
    int r = (GetRValue(c) * (100 - white_pct) + 255 * white_pct) / 100;
    int g = (GetGValue(c) * (100 - white_pct) + 255 * white_pct) / 100;
    int b = (GetBValue(c) * (100 - white_pct) + 255 * white_pct) / 100;
    return RGB(std::min(255, r), std::min(255, g), std::min(255, b));
}

void draw_fluent_icon(HDC dc, RECT box, FluentIcon icon, COLORREF color, int stroke) {
    int w = box.right - box.left;
    int h = box.bottom - box.top;
    int cx = (box.left + box.right) / 2;
    int cy = (box.top + box.bottom) / 2;
    int r = std::max(6, std::min(w, h) / 2 - 2);
    auto sc = [&](int v) -> int { return (v * r) / 10; };

    HPEN pen = CreatePen(PS_SOLID, std::max(1, stroke), color);
    HBRUSH br = CreateSolidBrush(color);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));

    switch (icon) {
        case FluentIcon::Wifi: {
            // 4 crisp ascending signal bars
            for (int i = 0; i < 4; ++i) {
                int bx = cx - sc(8) + i * std::max(3, sc(5));
                int bh = std::max(3, sc(3 + i * 2));
                int bw = std::max(2, sc(3));
                RECT bar = {bx, cy + sc(7) - bh, bx + bw, cy + sc(7)};
                FillRect(dc, &bar, br);
            }
            break;
        }
        case FluentIcon::Sound: {
            POINT spk[6] = {
                {cx - sc(8), cy - sc(2)}, {cx - sc(4), cy - sc(2)}, {cx + sc(1), cy - sc(7)},
                {cx + sc(1), cy + sc(7)}, {cx - sc(4), cy + sc(2)}, {cx - sc(8), cy + sc(2)}
            };
            SelectObject(dc, br);
            Polygon(dc, spk, 6);
            SelectObject(dc, GetStockObject(NULL_BRUSH));
            MoveToEx(dc, cx + sc(5), cy - sc(3), nullptr); LineTo(dc, cx + sc(5), cy + sc(4));
            MoveToEx(dc, cx + sc(8), cy - sc(6), nullptr); LineTo(dc, cx + sc(8), cy + sc(7));
            break;
        }
        case FluentIcon::Display: {
            RoundRect(dc, cx - sc(9), cy - sc(7), cx + sc(9), cy + sc(4), 3, 3);
            MoveToEx(dc, cx, cy + sc(4), nullptr); LineTo(dc, cx, cy + sc(8));
            MoveToEx(dc, cx - sc(5), cy + sc(8), nullptr); LineTo(dc, cx + sc(5), cy + sc(8));
            break;
        }
        case FluentIcon::Update: {
            // Circular sync ring + top-right arrowhead
            Arc(dc, cx - sc(7), cy - sc(7), cx + sc(8), cy + sc(8), cx + sc(6), cy - sc(4), cx + sc(7), cy + sc(2));
            MoveToEx(dc, cx + sc(3), cy - sc(7), nullptr); LineTo(dc, cx + sc(7), cy - sc(3)); LineTo(dc, cx + sc(2), cy - sc(2));
            break;
        }
        case FluentIcon::Privacy:
        case FluentIcon::Defender:
        case FluentIcon::CheckShield: {
            POINT sh[5] = {
                {cx, cy - sc(9)}, {cx + sc(8), cy - sc(5)}, {cx + sc(6), cy + sc(4)},
                {cx, cy + sc(9)}, {cx - sc(6), cy + sc(4)}
            };
            POINT sh6[6] = {
                {cx, cy - sc(9)}, {cx + sc(8), cy - sc(5)}, {cx + sc(6), cy + sc(4)},
                {cx, cy + sc(9)}, {cx - sc(6), cy + sc(4)}, {cx - sc(8), cy - sc(5)}
            };
            (void)sh;
            Polygon(dc, sh6, 6);
            if (icon != FluentIcon::Privacy) {
                MoveToEx(dc, cx - sc(3), cy, nullptr);
                LineTo(dc, cx - sc(1), cy + sc(3));
                LineTo(dc, cx + sc(4), cy - sc(3));
            } else {
                RECT dot = {cx - sc(2), cy - sc(2), cx + sc(2), cy + sc(3)};
                FillRect(dc, &dot, br);
            }
            break;
        }
        case FluentIcon::Bluetooth: {
            MoveToEx(dc, cx, cy - sc(8), nullptr); LineTo(dc, cx, cy + sc(8));
            MoveToEx(dc, cx - sc(5), cy - sc(4), nullptr); LineTo(dc, cx + sc(5), cy + sc(4)); LineTo(dc, cx, cy + sc(8));
            MoveToEx(dc, cx - sc(5), cy + sc(4), nullptr); LineTo(dc, cx + sc(5), cy - sc(4)); LineTo(dc, cx, cy - sc(8));
            break;
        }
        case FluentIcon::Apps:
        case FluentIcon::GridTools: {
            int g = std::max(2, sc(2));
            int b = std::max(4, sc(6));
            RoundRect(dc, cx - b - g / 2, cy - b - g / 2, cx - g / 2, cy - g / 2, 2, 2);
            RoundRect(dc, cx + g / 2, cy - b - g / 2, cx + b + g / 2, cy - g / 2, 2, 2);
            RoundRect(dc, cx - b - g / 2, cy + g / 2, cx - g / 2, cy + b + g / 2, 2, 2);
            RoundRect(dc, cx + g / 2, cy + g / 2, cx + b + g / 2, cy + b + g / 2, 2, 2);
            break;
        }
        case FluentIcon::DefaultApps: {
            RoundRect(dc, cx - sc(8), cy - sc(7), cx + sc(8), cy + sc(7), 3, 3);
            MoveToEx(dc, cx - sc(4), cy, nullptr); LineTo(dc, cx - sc(1), cy + sc(3)); LineTo(dc, cx + sc(4), cy - sc(3));
            break;
        }
        case FluentIcon::Tweaks:
        case FluentIcon::Sliders:
        case FluentIcon::ControlPanel: {
            for (int row = -1; row <= 1; ++row) {
                int y = cy + row * std::max(4, sc(5));
                MoveToEx(dc, cx - sc(8), y, nullptr); LineTo(dc, cx + sc(8), y);
                int kx = cx + (row == 0 ? sc(3) : -sc(3));
                RECT kn = {kx - 2, y - 2, kx + 3, y + 3};
                FillRect(dc, &kn, br);
            }
            break;
        }
        case FluentIcon::Shells:
        case FluentIcon::Desktops: {
            RoundRect(dc, cx - sc(9), cy - sc(7), cx + sc(3), cy + sc(2), 2, 2);
            RoundRect(dc, cx - sc(3), cy - sc(2), cx + sc(9), cy + sc(7), 2, 2);
            break;
        }
        case FluentIcon::Project: {
            RoundRect(dc, cx - sc(9), cy - sc(5), cx - sc(1), cy + sc(4), 2, 2);
            RoundRect(dc, cx + sc(1), cy - sc(5), cx + sc(9), cy + sc(4), 2, 2);
            MoveToEx(dc, cx - sc(5), cy + sc(7), nullptr); LineTo(dc, cx + sc(5), cy + sc(7));
            break;
        }
        case FluentIcon::ScreenClip: {
            int s = sc(7), t = sc(3);
            MoveToEx(dc, cx - s, cy - t, nullptr); LineTo(dc, cx - s, cy - s); LineTo(dc, cx - t, cy - s);
            MoveToEx(dc, cx + t, cy - s, nullptr); LineTo(dc, cx + s, cy - s); LineTo(dc, cx + s, cy - t);
            MoveToEx(dc, cx - s, cy + t, nullptr); LineTo(dc, cx - s, cy + s); LineTo(dc, cx - t, cy + s);
            MoveToEx(dc, cx + t, cy + s, nullptr); LineTo(dc, cx + s, cy + s); LineTo(dc, cx + s, cy + t);
            break;
        }
        case FluentIcon::Perf: {
            // Speedometer dial + needle
            Arc(dc, cx - sc(8), cy - sc(6), cx + sc(9), cy + sc(10), cx + sc(8), cy + sc(3), cx - sc(8), cy + sc(3));
            MoveToEx(dc, cx, cy + sc(4), nullptr); LineTo(dc, cx + sc(5), cy - sc(3));
            RECT hub = {cx - 2, cy + sc(2), cx + 3, cy + sc(6)};
            FillRect(dc, &hub, br);
            break;
        }
        case FluentIcon::Clipboard: {
            RoundRect(dc, cx - sc(6), cy - sc(5), cx + sc(7), cy + sc(8), 2, 2);
            RECT clip = {cx - sc(3), cy - sc(8), cx + sc(4), cy - sc(3)};
            FillRect(dc, &clip, br);
            break;
        }
        case FluentIcon::Emoji: {
            Ellipse(dc, cx - sc(8), cy - sc(8), cx + sc(9), cy + sc(9));
            RECT e1 = {cx - sc(4), cy - sc(3), cx - sc(1), cy};
            RECT e2 = {cx + sc(2), cy - sc(3), cx + sc(5), cy};
            FillRect(dc, &e1, br); FillRect(dc, &e2, br);
            Arc(dc, cx - sc(4), cy - sc(1), cx + sc(5), cy + sc(6), cx - sc(4), cy + sc(2), cx + sc(5), cy + sc(2));
            break;
        }
        case FluentIcon::Power: {
            // Lightning bolt
            POINT bolt[6] = {
                {cx + sc(1), cy - sc(8)}, {cx - sc(6), cy + sc(1)}, {cx, cy + sc(1)},
                {cx - sc(1), cy + sc(8)}, {cx + sc(6), cy - sc(1)}, {cx, cy - sc(1)}
            };
            SelectObject(dc, br);
            Polygon(dc, bolt, 6);
            break;
        }
        case FluentIcon::Rescue: {
            // Medical/rescue cross inside rounded square
            RoundRect(dc, cx - sc(8), cy - sc(8), cx + sc(8), cy + sc(8), 4, 4);
            RECT hbar = {cx - sc(5), cy - 1, cx + sc(5), cy + 2};
            RECT vbar = {cx - 1, cy - sc(5), cx + 2, cy + sc(5)};
            FillRect(dc, &hbar, br);
            FillRect(dc, &vbar, br);
            break;
        }
        case FluentIcon::Clock: {
            Ellipse(dc, cx - sc(8), cy - sc(8), cx + sc(9), cy + sc(9));
            MoveToEx(dc, cx, cy, nullptr); LineTo(dc, cx, cy - sc(5));
            MoveToEx(dc, cx, cy, nullptr); LineTo(dc, cx + sc(4), cy + sc(2));
            break;
        }
        case FluentIcon::Store: {
            // Shopping bag / package box
            RoundRect(dc, cx - sc(7), cy - sc(3), cx + sc(7), cy + sc(8), 2, 2);
            Arc(dc, cx - sc(4), cy - sc(8), cx + sc(5), cy, cx + sc(5), cy - sc(3), cx - sc(4), cy - sc(3));
            break;
        }
        case FluentIcon::Photos: {
            RoundRect(dc, cx - sc(8), cy - sc(7), cx + sc(8), cy + sc(7), 2, 2);
            MoveToEx(dc, cx - sc(6), cy + sc(4), nullptr);
            LineTo(dc, cx - sc(1), cy - sc(1));
            LineTo(dc, cx + sc(2), cy + sc(2));
            LineTo(dc, cx + sc(5), cy - sc(2));
            LineTo(dc, cx + sc(7), cy + sc(4));
            break;
        }
        case FluentIcon::DiskSpace: {
            // Pie / drive cylinder chart
            Ellipse(dc, cx - sc(8), cy - sc(8), cx + sc(9), cy + sc(9));
            MoveToEx(dc, cx, cy, nullptr); LineTo(dc, cx, cy - sc(8));
            MoveToEx(dc, cx, cy, nullptr); LineTo(dc, cx + sc(7), cy + sc(3));
            break;
        }
        case FluentIcon::Search: {
            Ellipse(dc, cx - sc(7), cy - sc(7), cx + sc(4), cy + sc(4));
            MoveToEx(dc, cx + sc(3), cy + sc(3), nullptr);
            LineTo(dc, cx + sc(8), cy + sc(8));
            break;
        }
        case FluentIcon::Recorder: {
            RoundRect(dc, cx - sc(3), cy - sc(8), cx + sc(4), cy + sc(2), 5, 5);
            Arc(dc, cx - sc(6), cy - sc(3), cx + sc(7), cy + sc(6), cx - sc(6), cy + sc(1), cx + sc(7), cy + sc(1));
            MoveToEx(dc, cx, cy + sc(6), nullptr); LineTo(dc, cx, cy + sc(9));
            MoveToEx(dc, cx - sc(4), cy + sc(9), nullptr); LineTo(dc, cx + sc(4), cy + sc(9));
            break;
        }
        case FluentIcon::Camera: {
            RoundRect(dc, cx - sc(8), cy - sc(4), cx + sc(8), cy + sc(6), 3, 3);
            RECT top = {cx - sc(3), cy - sc(7), cx + sc(4), cy - sc(4)};
            FillRect(dc, &top, br);
            Ellipse(dc, cx - sc(3), cy - sc(2), cx + sc(4), cy + sc(5));
            break;
        }
        case FluentIcon::Users: {
            Ellipse(dc, cx - sc(4), cy - sc(8), cx + sc(4), cy - sc(1));
            Arc(dc, cx - sc(7), cy + sc(1), cx + sc(8), cy + sc(12), cx + sc(8), cy + sc(7), cx - sc(7), cy + sc(7));
            break;
        }
        case FluentIcon::TrashClean: {
            MoveToEx(dc, cx - sc(7), cy - sc(5), nullptr); LineTo(dc, cx + sc(7), cy - sc(5));
            RECT cap = {cx - sc(3), cy - sc(8), cx + sc(4), cy - sc(5)};
            FillRect(dc, &cap, br);
            RoundRect(dc, cx - sc(5), cy - sc(4), cx + sc(6), cy + sc(8), 2, 2);
            MoveToEx(dc, cx - sc(2), cy - sc(1), nullptr); LineTo(dc, cx - sc(2), cy + sc(5));
            MoveToEx(dc, cx + sc(2), cy - sc(1), nullptr); LineTo(dc, cx + sc(2), cy + sc(5));
            break;
        }
    }

    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
    DeleteObject(br);
}

void draw_fluent_icon_badge(HDC dc, RECT box, FluentIcon icon, COLORREF accent, int radius) {
    COLORREF fill = blend_color_with_white(accent, 88);
    COLORREF bdr  = blend_color_with_white(accent, 72);
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, bdr);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, box.left, box.top, box.right, box.bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);

    RECT inner = box;
    int pad = std::max<int>(4, static_cast<int>((box.right - box.left) / 5));
    InflateRect(&inner, -pad, -pad);
    draw_fluent_icon(dc, inner, icon, accent, (box.right - box.left >= 36) ? 2 : 2);
}

void apply_winui3_window_frame(HWND hwnd, bool dark, bool borderless_popup) {
    if (!hwnd) return;
    bool dwm_rounded = false;
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm) {
        using DwmSetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
        auto fn = reinterpret_cast<DwmSetAttrFn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
        if (fn) {
            BOOL d = dark ? TRUE : FALSE;
            if (FAILED(fn(hwnd, 20, &d, sizeof(d)))) {
                fn(hwnd, 19, &d, sizeof(d));
            }
            // DWMWA_WINDOW_CORNER_PREFERENCE (33) = DWMWCP_ROUND (2) — native Win11 rounded corners + shadow!
            DWORD corner = 2;
            if (SUCCEEDED(fn(hwnd, 33, &corner, sizeof(corner)))) {
                dwm_rounded = true;
            }
            // DWMWA_BORDER_COLOR (34) — refined Fluent outer stroke
            FluentPalette pal = get_fluent_palette(dark);
            COLORREF bdr = pal.border_strong;
            fn(hwnd, 34, &bdr, sizeof(bdr));
        }
        FreeLibrary(dwm);
    }

    // Fallback crisp rounded corner region on Win7/8/10/Wine borderless popups!
    if (borderless_popup && !dwm_rounded) {
        RECT wr = {};
        GetWindowRect(hwnd, &wr);
        int w = wr.right - wr.left;
        int h = wr.bottom - wr.top;
        if (w > 20 && h > 20) {
            HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, 18, 18);
            if (rgn) SetWindowRgn(hwnd, rgn, TRUE);
        }
    }
}

void draw_fluent_card(HDC dc, RECT r, const FluentPalette& p, int radius, bool filled_accent) {
    COLORREF fill = filled_accent ? p.accent : p.card;
    COLORREF bdr  = filled_accent ? p.accent : p.border;
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, bdr);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);

    // Subtle Fluent bottom elevation bevel line
    if (!filled_accent && (r.right - r.left) > radius * 2) {
        HPEN bpen = CreatePen(PS_SOLID, 1, p.border_strong);
        HGDIOBJ op2 = SelectObject(dc, bpen);
        MoveToEx(dc, r.left + radius / 2, r.bottom - 1, nullptr);
        LineTo(dc, r.right - radius / 2, r.bottom - 1);
        SelectObject(dc, op2);
        DeleteObject(bpen);
    }
}

void draw_fluent_flyout_bg(HDC dc, HWND hwnd, const FluentPalette& p) {
    RECT cr = {};
    GetClientRect(hwnd, &cr);
    HBRUSH bg = CreateSolidBrush(p.bg);
    FillRect(dc, &cr, bg);
    DeleteObject(bg);

    // Crisp outer rounded WinUI 3 elevation hairline
    HPEN pen = CreatePen(PS_SOLID, 1, p.border_strong);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, 0, 0, cr.right, cr.bottom, 16, 16);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

static std::wstring unescape_win32_amp(const wchar_t* text) {
    std::wstring clean;
    if (!text) return clean;
    for (size_t i = 0; text[i]; ++i) {
        if (text[i] == L'&' && text[i + 1] == L'&') {
            clean.push_back(L'&');
            ++i;
        } else {
            clean.push_back(text[i]);
        }
    }
    return clean;
}

void draw_fluent_button(const DRAWITEMSTRUCT* dis, FluentBtnStyle style, bool dark,
                        bool active_state, const wchar_t* glyph, const wchar_t* sublabel) {
    if (!dis) return;
    HDC dc = dis->hDC;
    RECT r = dis->rcItem;
    FluentPalette p = get_fluent_palette(dark);
    bool pressed  = (dis->itemState & ODS_SELECTED) != 0;
    bool focused  = (dis->itemState & ODS_FOCUS) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    // Clear corners to parent bg
    HBRUSH bg_br = CreateSolidBrush(p.bg);
    FillRect(dc, &r, bg_br);
    DeleteObject(bg_br);

    RECT cr = r;
    if (pressed) OffsetRect(&cr, 0, 1);

    wchar_t raw_txt[256] = {};
    GetWindowTextW(dis->hwndItem, raw_txt, 255);
    std::wstring label = unescape_win32_amp(raw_txt);

    COLORREF fill = p.card;
    COLORREF bdr  = p.border;
    COLORREF txt  = p.text;
    COLORREF sub_c = p.text_muted;
    int radius = 8;

    if (style == FluentBtnStyle::Accent || (style == FluentBtnStyle::ToggleTile && active_state)) {
        fill  = pressed ? p.accent_hover : p.accent;
        bdr   = p.accent;
        txt   = p.accent_text;
        sub_c = p.accent_text;
        radius = (style == FluentBtnStyle::ToggleTile) ? 10 : 8;
    } else if (style == FluentBtnStyle::Subtle) {
        fill = pressed ? p.card_pressed : (focused ? p.card_hover : p.bg);
        bdr  = pressed ? p.border : (focused ? p.border : p.bg);
        txt  = p.text;
        radius = 8;
    } else if (style == FluentBtnStyle::ListCard) {
        fill = active_state ? p.card_hover : (pressed ? p.card_pressed : p.card);
        bdr  = active_state ? p.accent : p.border;
        radius = 10;
    } else if (style == FluentBtnStyle::ToggleTile) {
        fill = pressed ? p.card_pressed : p.card;
        bdr  = p.border;
        radius = 10;
    } else { // Standard
        fill = pressed ? p.card_pressed : p.card;
        bdr  = focused ? p.accent : p.border;
        radius = 8;
    }

    if (disabled) {
        fill = p.card_pressed;
        bdr  = p.border;
        txt  = p.text_muted;
    }

    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, (focused && style != FluentBtnStyle::Subtle) ? 2 : 1, bdr);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen);
    RoundRect(dc, cr.left, cr.top, cr.right, cr.bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    DeleteObject(pen);

    // Subtle Fluent bottom bevel on elevated non-accent buttons
    if (!disabled && !pressed && style != FluentBtnStyle::Subtle && style != FluentBtnStyle::Accent &&
        !(style == FluentBtnStyle::ToggleTile && active_state)) {
        HPEN bp = CreatePen(PS_SOLID, 1, p.border_strong);
        HGDIOBJ op2 = SelectObject(dc, bp);
        MoveToEx(dc, cr.left + 5, cr.bottom - 1, nullptr);
        LineTo(dc, cr.right - 5, cr.bottom - 1);
        SelectObject(dc, op2);
        DeleteObject(bp);
    }

    SetBkMode(dc, TRANSPARENT);
    if (style == FluentBtnStyle::ToggleTile) {
        if (glyph && glyph[0]) {
            RECT gr = {cr.left + 4, cr.top + 6, cr.right - 4, cr.top + 28};
            SetTextColor(dc, txt);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(15, FW_SEMIBOLD));
            DrawTextW(dc, glyph, -1, &gr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);
        }
        RECT lr = {cr.left + 4, (glyph && glyph[0]) ? cr.top + 27 : cr.top + 4, cr.right - 4, cr.bottom - 4};
        SetTextColor(dc, txt);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(11, active_state ? FW_SEMIBOLD : FW_NORMAL));
        DrawTextW(dc, label.c_str(), -1, &lr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
    } else if (style == FluentBtnStyle::ListCard) {
        int lx = cr.left + 14;
        if (active_state) {
            RECT pill = {cr.left + 4, cr.top + 12, cr.left + 8, cr.bottom - 12};
            HBRUSH pb = CreateSolidBrush(p.accent);
            FillRect(dc, &pill, pb);
            DeleteObject(pb);
        }
        if (glyph && glyph[0]) {
            RECT gr = {cr.left + 12, cr.top + 6, cr.left + 46, cr.bottom - 6};
            SetTextColor(dc, active_state ? p.accent : p.text);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(18, FW_SEMIBOLD));
            DrawTextW(dc, glyph, -1, &gr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);
            lx = cr.left + 64;
        }
        if (sublabel && sublabel[0]) {
            RECT tr = {lx, cr.top + 10, cr.right - 12, cr.top + 30};
            SetTextColor(dc, txt);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
            DrawTextW(dc, label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            RECT sr = {lx, cr.top + 30, cr.right - 12, cr.bottom - 8};
            SetTextColor(dc, sub_c);
            SelectObject(dc, get_fluent_font(11, FW_NORMAL));
            DrawTextW(dc, sublabel, -1, &sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);
        } else {
            RECT tr = {lx, cr.top + 4, cr.right - 12, cr.bottom - 4};
            SetTextColor(dc, txt);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
            DrawTextW(dc, label.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);
        }
    } else {
        SetTextColor(dc, txt);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(12, (style == FluentBtnStyle::Accent) ? FW_SEMIBOLD : FW_NORMAL));
        DrawTextW(dc, label.c_str(), -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
    }
}

void draw_fluent_slider(HDC dc, RECT r, int value, int min_v, int max_v, bool dark,
                        const wchar_t* icon_glyph, const wchar_t* label, const wchar_t* val_text) {
    FluentPalette p = get_fluent_palette(dark);
    if (max_v <= min_v) max_v = min_v + 1;
    value = std::max(min_v, std::min(max_v, value));
    double frac = static_cast<double>(value - min_v) / static_cast<double>(max_v - min_v);

    SetBkMode(dc, TRANSPARENT);
    int tx = r.left;
    if (icon_glyph && icon_glyph[0]) {
        RECT ir = {r.left, r.top, r.left + 26, r.bottom};
        SetTextColor(dc, p.text);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(14, FW_SEMIBOLD));
        DrawTextW(dc, icon_glyph, -1, &ir, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
        tx = r.left + 30;
    }

    int val_w = (val_text && val_text[0]) ? 40 : 0;
    if (label && label[0]) {
        RECT lr = {tx, r.top, tx + 74, r.bottom};
        SetTextColor(dc, p.text);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_NORMAL));
        DrawTextW(dc, label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
        tx += 76;
    }

    int track_l = tx + 8;
    int track_r = r.right - val_w - 8;
    int cy = (r.top + r.bottom) / 2;
    if (track_r > track_l + 12) {
        // Inactive rounded track (4px tall)
        HBRUSH tb = CreateSolidBrush(p.track_bg);
        HPEN tp = CreatePen(PS_SOLID, 1, p.track_bg);
        HGDIOBJ ob = SelectObject(dc, tb);
        HGDIOBJ op = SelectObject(dc, tp);
        RoundRect(dc, track_l, cy - 2, track_r, cy + 3, 4, 4);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(tb);
        DeleteObject(tp);

        // Active Cobalt Blue filled track
        int thumb_x = track_l + static_cast<int>(frac * (track_r - track_l));
        if (thumb_x > track_l + 2) {
            HBRUSH ab = CreateSolidBrush(p.accent);
            HPEN ap = CreatePen(PS_SOLID, 1, p.accent);
            HGDIOBJ ob2 = SelectObject(dc, ab);
            HGDIOBJ op2 = SelectObject(dc, ap);
            RoundRect(dc, track_l, cy - 2, thumb_x, cy + 3, 4, 4);
            SelectObject(dc, ob2);
            SelectObject(dc, op2);
            DeleteObject(ab);
            DeleteObject(ap);
        }

        // WinUI 3 Circular Thumb (outer white ring + Cobalt Blue center dot)
        HBRUSH wb = CreateSolidBrush(p.card);
        HPEN wp = CreatePen(PS_SOLID, 1, p.border_strong);
        HGDIOBJ ob3 = SelectObject(dc, wb);
        HGDIOBJ op3 = SelectObject(dc, wp);
        Ellipse(dc, thumb_x - 9, cy - 9, thumb_x + 10, cy + 10);
        SelectObject(dc, ob3);
        SelectObject(dc, op3);
        DeleteObject(wb);
        DeleteObject(wp);

        HBRUSH db = CreateSolidBrush(p.accent);
        HPEN dp = CreatePen(PS_SOLID, 1, p.accent);
        HGDIOBJ ob4 = SelectObject(dc, db);
        HGDIOBJ op4 = SelectObject(dc, dp);
        Ellipse(dc, thumb_x - 5, cy - 5, thumb_x + 6, cy + 6);
        SelectObject(dc, ob4);
        SelectObject(dc, op4);
        DeleteObject(db);
        DeleteObject(dp);
    }

    if (val_text && val_text[0]) {
        RECT vr = {r.right - val_w, r.top, r.right, r.bottom};
        SetTextColor(dc, p.text_muted);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_SEMIBOLD));
        DrawTextW(dc, val_text, -1, &vr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
    }
}

void draw_fluent_toggle_switch(HDC dc, RECT r, bool on, bool dark, const wchar_t* label) {
    FluentPalette p = get_fluent_palette(dark);
    int cy = (r.top + r.bottom) / 2;
    int px = r.left;
    int pw = 40, ph = 20;

    HBRUSH pill_br = CreateSolidBrush(on ? p.accent : p.card);
    HPEN pill_pen = CreatePen(PS_SOLID, 1, on ? p.accent : p.text_muted);
    HGDIOBJ ob = SelectObject(dc, pill_br);
    HGDIOBJ op = SelectObject(dc, pill_pen);
    RoundRect(dc, px, cy - ph / 2, px + pw, cy + ph / 2, ph, ph);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pill_br);
    DeleteObject(pill_pen);

    int kx = on ? (px + pw - 16) : (px + 4);
    HBRUSH kb = CreateSolidBrush(on ? p.accent_text : p.text_muted);
    HPEN kp = CreatePen(PS_SOLID, 1, on ? p.accent_text : p.text_muted);
    HGDIOBJ ob2 = SelectObject(dc, kb);
    HGDIOBJ op2 = SelectObject(dc, kp);
    Ellipse(dc, kx, cy - 6, kx + 12, cy + 6);
    SelectObject(dc, ob2);
    SelectObject(dc, op2);
    DeleteObject(kb);
    DeleteObject(kp);

    if (label && label[0]) {
        RECT lr = {px + pw + 10, r.top, r.right, r.bottom};
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, p.text);
        HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_NORMAL));
        DrawTextW(dc, label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of);
    }
}

void style_modern_listview(HWND lv, bool classic_mode) {
    if (!lv) return;
    DWORD ex = ListView_GetExtendedListViewStyle(lv);
    ex &= ~static_cast<DWORD>(LVS_EX_GRIDLINES);
    ex |= LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP;
    ListView_SetExtendedListViewStyle(lv, ex);
    if (!classic_mode) {
        HMODULE ux = LoadLibraryW(L"uxtheme.dll");
        if (ux) {
            using SetWinThemeFn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
            auto fn = reinterpret_cast<SetWinThemeFn>(GetProcAddress(ux, "SetWindowTheme"));
            if (fn) fn(lv, L"Explorer", nullptr);
            FreeLibrary(ux);
        }
    }
}

void draw_pro_button(const DRAWITEMSTRUCT* dis, COLORREF fill, COLORREF border,
                     COLORREF text_col, int radius, HFONT font, COLORREF left_accent) {
    if (!dis) return;
    HDC dc = dis->hDC;
    RECT r = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    bool disabled = (dis->itemState & ODS_DISABLED) != 0;

    auto darken = [](COLORREF c, int delta) -> COLORREF {
        int rr = std::max(0, static_cast<int>(GetRValue(c)) - delta);
        int gg = std::max(0, static_cast<int>(GetGValue(c)) - delta);
        int bb = std::max(0, static_cast<int>(GetBValue(c)) - delta);
        return RGB(rr, gg, bb);
    };

    COLORREF use_fill = disabled ? RGB(232, 236, 242) : (pressed ? darken(fill, 14) : fill);
    COLORREF use_bdr  = focused ? kColGold : (disabled ? RGB(205, 211, 220) : border);
    COLORREF use_txt  = disabled ? RGB(145, 154, 168) : text_col;

    RECT cr = r;
    if (pressed) OffsetRect(&cr, 0, 1);

    HBRUSH br = CreateSolidBrush(use_fill);
    HPEN pen = CreatePen(PS_SOLID, focused ? 2 : 1, use_bdr);
    HGDIOBJ old_br = SelectObject(dc, br);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    RoundRect(dc, cr.left, cr.top, cr.right, cr.bottom, radius, radius);
    SelectObject(dc, old_br);
    SelectObject(dc, old_pen);
    DeleteObject(br);
    DeleteObject(pen);

    // Subtle WinUI 3 bottom elevation hairline on light cards
    if (!disabled && !pressed && GetRValue(fill) > 220 && GetGValue(fill) > 220) {
        HPEN bp = CreatePen(PS_SOLID, 1, RGB(196, 205, 218));
        HGDIOBJ op2 = SelectObject(dc, bp);
        MoveToEx(dc, cr.left + 6, cr.bottom - 1, nullptr);
        LineTo(dc, cr.right - 6, cr.bottom - 1);
        SelectObject(dc, op2);
        DeleteObject(bp);
    }

    if (left_accent != CLR_INVALID && !disabled) {
        // Sleek rounded WinUI 3 left accent pill indicator
        HBRUSH abr = CreateSolidBrush(left_accent);
        HPEN apen = CreatePen(PS_SOLID, 1, left_accent);
        HGDIOBJ ob2 = SelectObject(dc, abr);
        HGDIOBJ op2 = SelectObject(dc, apen);
        RoundRect(dc, cr.left + 4, cr.top + 10, cr.left + 8, cr.bottom - 10, 4, 4);
        SelectObject(dc, ob2);
        SelectObject(dc, op2);
        DeleteObject(abr);
        DeleteObject(apen);
    }

    wchar_t text[256] = {};
    GetWindowTextW(dis->hwndItem, text, 255);
    std::wstring clean = unescape_win32_amp(text);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, use_txt);
    HGDIOBJ old_f = SelectObject(dc, font ? font : get_ui_font());
    RECT tr = cr;
    if (left_accent != CLR_INVALID) tr.left += 12;
    tr.right -= 6;
    DrawTextW(dc, clean.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old_f);
}

namespace {

static const wchar_t* kProChromeProp = L"W32B_PRO_CHROME";

struct ProChromeData {
    WNDPROC orig_proc = nullptr;
    HINSTANCE hInst = nullptr;
    HICON icon = nullptr;
    std::wstring title;
    std::wstring subtitle;
    int header_h = kProHeaderH;
    bool compact = false;
    bool classic_mode = false;
    HWND tab_hwnd = nullptr;
};

struct ShiftCtx {
    HWND parent = nullptr;
    int dy = 0;
    bool classic_mode = false;
    HWND tab_hwnd = nullptr;
};

bool is_ctrl_inside_tab(HWND tab_hwnd, HWND ctrl) {
    if (!tab_hwnd || !ctrl || !IsWindowVisible(tab_hwnd)) return false;
    RECT tr = {};
    RECT cr = {};
    GetWindowRect(tab_hwnd, &tr);
    GetWindowRect(ctrl, &cr);
    tr.top += 22;
    POINT mid = {(cr.left + cr.right) / 2, (cr.top + cr.bottom) / 2};
    return PtInRect(&tr, mid) != FALSE;
}

BOOL CALLBACK enum_shift_and_style(HWND child, LPARAM lp) {
    auto* ctx = reinterpret_cast<ShiftCtx*>(lp);
    if (GetParent(child) != ctx->parent) return TRUE;

    wchar_t cls[64] = {};
    GetClassNameW(child, cls, 63);

    if (_wcsicmp(cls, STATUSCLASSNAMEW) == 0) {
        SendMessageW(child, WM_SIZE, 0, 0);
        return TRUE;
    }
    if (_wcsicmp(cls, WC_TABCONTROLW) == 0) {
        ctx->tab_hwnd = child;
    }
    if (_wcsicmp(cls, WC_LISTVIEWW) == 0) {
        style_modern_listview(child, ctx->classic_mode);
    }

    RECT r = {};
    GetWindowRect(child, &r);
    POINT pt = {r.left, r.top};
    ScreenToClient(ctx->parent, &pt);
    SetWindowPos(child, nullptr, pt.x, pt.y + ctx->dy, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    return TRUE;
}

LRESULT CALLBACK pro_chrome_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<ProChromeData*>(GetPropW(hwnd, kProChromeProp));
    if (!d || !d->orig_proc) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_ERASEBKGND: {
            HDC dc = reinterpret_cast<HDC>(wp);
            RECT cr = {};
            GetClientRect(hwnd, &cr);

            // Modern Fluent Header Surface (clean deep slate-navy with Cobalt Blue bottom accent line)
            RECT hdr = {0, 0, cr.right, d->header_h - 2};
            HBRUSH nbr = CreateSolidBrush(kColNavy);
            FillRect(dc, &hdr, nbr);
            DeleteObject(nbr);

            RECT accent = {0, d->header_h - 2, cr.right, d->header_h};
            HBRUSH gbr = CreateSolidBrush(kColGold);
            FillRect(dc, &accent, gbr);
            DeleteObject(gbr);

            // Fluent Mica-light body surface
            RECT body = {0, d->header_h, cr.right, cr.bottom};
            FillRect(dc, &body, get_canvas_brush());

            int icon_sz = d->compact ? 22 : 34;
            int icon_x = d->compact ? 10 : 14;
            int icon_y = (d->header_h - 2 - icon_sz) / 2;
            if (d->icon) {
                DrawIconEx(dc, icon_x, icon_y, d->icon, icon_sz, icon_sz, 0, nullptr, DI_NORMAL);
            }

            SetBkMode(dc, TRANSPARENT);
            int text_x = icon_x + icon_sz + 10;
            if (d->compact) {
                RECT tr = {text_x, 0, cr.right - 10, d->header_h - 2};
                SetTextColor(dc, RGB(255, 255, 255));
                HGDIOBJ old_f = SelectObject(dc, get_ui_bold_font());
                DrawTextW(dc, d->title.c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(dc, old_f);
            } else {
                RECT tr = {text_x, 8, cr.right - 14, 32};
                SetTextColor(dc, RGB(255, 255, 255));
                HGDIOBJ old_f = SelectObject(dc, get_header_title_font());
                DrawTextW(dc, d->title.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);

                if (!d->subtitle.empty()) {
                    RECT sr = {text_x, 33, cr.right - 14, 52};
                    SetTextColor(dc, RGB(194, 218, 248));
                    SelectObject(dc, get_header_sub_font());
                    DrawTextW(dc, d->subtitle.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
                }
                SelectObject(dc, old_f);
            }
            return 1;
        }

        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (!d->classic_mode && is_ctrl_inside_tab(d->tab_hwnd, ctrl)) {
                SetBkColor(dc, kColSurface);
                SetTextColor(dc, kColTextPrimary);
                return reinterpret_cast<LRESULT>(get_surface_brush());
            }
            SetBkColor(dc, kColCanvas);
            SetTextColor(dc, kColTextPrimary);
            return reinterpret_cast<LRESULT>(get_canvas_brush());
        }

        case WM_CTLCOLORBTN: {
            HDC dc = reinterpret_cast<HDC>(wp);
            HWND ctrl = reinterpret_cast<HWND>(lp);
            if (!d->classic_mode && is_ctrl_inside_tab(d->tab_hwnd, ctrl)) {
                SetBkColor(dc, kColSurface);
                return reinterpret_cast<LRESULT>(get_surface_brush());
            }
            SetBkColor(dc, kColCanvas);
            return reinterpret_cast<LRESULT>(get_canvas_brush());
        }

        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, TRUE);
            break;

        case WM_NCDESTROY: {
            WNDPROC orig = d->orig_proc;
            RemovePropW(hwnd, kProChromeProp);
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(orig));
            delete d;
            return CallWindowProcW(orig, hwnd, msg, wp, lp);
        }
    }
    return CallWindowProcW(d->orig_proc, hwnd, msg, wp, lp);
}

} // namespace

void install_pro_chrome(HWND hwnd, HINSTANCE hInst,
                        const wchar_t* title, const wchar_t* subtitle,
                        bool compact_flyout) {
    if (!hwnd) return;
    apply_app_icon(hInst, hwnd);

    int hdr_h = compact_flyout ? kCompactHeaderH : kProHeaderH;
    bool classic_mode = false;
    bool dark_mode = false;
    {
        std::wstring ini = get_exe_dir() + L"\\win32bridge.ini";
        if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) {
            ini = get_appdata_dir() + L"\\win32bridge.ini";
        }
        HANDLE hf = CreateFileW(ini.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            char buf[2048] = {};
            DWORD rd = 0;
            if (ReadFile(hf, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0) {
                std::string s(buf, rd);
                if (s.find("theme_mode=classic") != std::string::npos) classic_mode = true;
                else if (s.find("theme_mode=dark") != std::string::npos) dark_mode = true;
            }
            CloseHandle(hf);
        }
    }

    if (!classic_mode) {
        apply_winui3_window_frame(hwnd, dark_mode, false);
    }

    ShiftCtx ctx;
    ctx.parent = hwnd;
    ctx.dy = hdr_h;
    ctx.classic_mode = classic_mode;
    EnumChildWindows(hwnd, enum_shift_and_style, reinterpret_cast<LPARAM>(&ctx));

    RECT wr = {};
    GetWindowRect(hwnd, &wr);
    int w = wr.right - wr.left;
    int h = (wr.bottom - wr.top) + hdr_h;
    SetWindowPos(hwnd, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    auto* data = new ProChromeData();
    data->hInst = hInst;
    data->icon = get_app_icon(hInst, compact_flyout);
    data->title = title ? title : L"Win32Bridge";
    data->subtitle = subtitle ? subtitle : L"";
    data->header_h = hdr_h;
    data->compact = compact_flyout;
    data->classic_mode = classic_mode;
    data->tab_hwnd = ctx.tab_hwnd;
    data->orig_proc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(pro_chrome_proc)));
    SetPropW(hwnd, kProChromeProp, data);

    InvalidateRect(hwnd, nullptr, TRUE);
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
