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

bool launch_sibling_exe(const std::wstring& exe_name, const std::wstring& args) {
    std::wstring full = get_exe_dir() + L"\\" + exe_name;
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_FLAG_NO_UI;
    sei.lpVerb = L"open";
    sei.lpFile = full.c_str();
    sei.lpParameters = args.empty() ? nullptr : args.c_str();
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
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
