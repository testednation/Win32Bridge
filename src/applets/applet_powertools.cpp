#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Classic Context Menu Verb HKCU keys (100% Reversible)
const wchar_t* kVerbCmdDir      = L"Software\\Classes\\Directory\\shell\\W32B_OpenCmdHere";
const wchar_t* kVerbCmdBg       = L"Software\\Classes\\Directory\\Background\\shell\\W32B_OpenCmdHere";
const wchar_t* kVerbCopyFile    = L"Software\\Classes\\*\\shell\\W32B_CopyFullPath";
const wchar_t* kVerbCopyDir     = L"Software\\Classes\\Directory\\shell\\W32B_CopyFullPath";
const wchar_t* kVerbSha256      = L"Software\\Classes\\*\\shell\\W32B_Sha256Hash";
const wchar_t* kVerbTakeOwnFile = L"Software\\Classes\\*\\shell\\W32B_TakeOwnership";
const wchar_t* kVerbTakeOwnDir  = L"Software\\Classes\\Directory\\shell\\W32B_TakeOwnership";
const wchar_t* kWinlogonHklm    = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";

bool pt_key_exists(HKEY root, const wchar_t* subkey) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) == ERROR_SUCCESS) {
        RegCloseKey(hk);
        return true;
    }
    return false;
}

bool pt_write_sz(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    DWORD cb = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    bool ok = (RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

std::wstring pt_read_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return {};
    DWORD type = 0, cb = 0;
    std::wstring out;
    if (RegQueryValueExW(hk, name, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && cb > 0) {
        out.resize(cb / sizeof(wchar_t));
        if (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out[0]), &cb) == ERROR_SUCCESS) {
            while (!out.empty() && out.back() == L'\0') out.pop_back();
        } else {
            out.clear();
        }
    }
    RegCloseKey(hk);
    return out;
}

void pt_delete_val(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
        RegDeleteValueW(hk, name);
        RegCloseKey(hk);
    }
}

void install_verb_pair(const wchar_t* base_key, const wchar_t* label, const wchar_t* cmd, const wchar_t* icon) {
    pt_write_sz(HKEY_CURRENT_USER, base_key, nullptr, label);
    if (icon && icon[0]) pt_write_sz(HKEY_CURRENT_USER, base_key, L"Icon", icon);
    std::wstring cmd_key = std::wstring(base_key) + L"\\command";
    pt_write_sz(HKEY_CURRENT_USER, cmd_key.c_str(), nullptr, cmd);
}

// ============================================================================
// Disk Space Analyzer (Pure Win32 FindFirstFileW + GDI Proportional Bar)
// ============================================================================

struct DiskEntry {
    std::wstring name;
    std::wstring full_path;
    bool is_dir = false;
    ULONGLONG bytes = 0;
    ULONGLONG file_count = 0;
};

std::wstring fmt_size_pretty(ULONGLONG b) {
    wchar_t buf[64];
    if (b >= (1ULL << 30)) swprintf(buf, 63, L"%.2f GB", static_cast<double>(b) / (1024.0 * 1024.0 * 1024.0));
    else if (b >= (1ULL << 20)) swprintf(buf, 63, L"%.1f MB", static_cast<double>(b) / (1024.0 * 1024.0));
    else if (b >= 1024ULL) swprintf(buf, 63, L"%.1f KB", static_cast<double>(b) / 1024.0);
    else swprintf(buf, 63, L"%llu B", static_cast<unsigned long long>(b));
    return buf;
}

ULONGLONG measure_folder_recursive(const std::wstring& dir, ULONGLONG& files_out, int depth, int& budget) {
    if (depth > 8 || budget <= 0) return 0;
    ULONGLONG total = 0;
    std::wstring pat = dir;
    if (!pat.empty() && pat.back() != L'\\') pat += L"\\";
    pat += L"*";
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (--budget <= 0) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue; // skip junctions/symlinks safely
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            std::wstring sub = dir;
            if (!sub.empty() && sub.back() != L'\\') sub += L"\\";
            sub += fd.cFileName;
            total += measure_folder_recursive(sub, files_out, depth + 1, budget);
        } else {
            ULARGE_INTEGER u;
            u.LowPart = fd.nFileSizeLow;
            u.HighPart = fd.nFileSizeHigh;
            total += u.QuadPart;
            ++files_out;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return total;
}

std::vector<DiskEntry> scan_top_level_disk_usage(const std::wstring& root_dir, ULONGLONG& out_total_bytes, bool& out_capped) {
    std::vector<DiskEntry> items;
    out_total_bytes = 0;
    out_capped = false;
    std::wstring base = root_dir;
    while (base.size() > 3 && (base.back() == L'\\' || base.back() == L'/')) base.pop_back();
    std::wstring pat = base;
    if (!pat.empty() && pat.back() != L'\\') pat += L"\\";
    pat += L"*";

    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return items;
    int budget = 35000; // fast responsive cap (~1-2s even on big drives)
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        DiskEntry e;
        e.name = fd.cFileName;
        e.full_path = base + ((base.empty() || base.back() == L'\\') ? L"" : L"\\") + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            e.is_dir = true;
            e.bytes = measure_folder_recursive(e.full_path, e.file_count, 0, budget);
        } else {
            e.is_dir = false;
            ULARGE_INTEGER u;
            u.LowPart = fd.nFileSizeLow;
            u.HighPart = fd.nFileSizeHigh;
            e.bytes = u.QuadPart;
            e.file_count = 1;
        }
        out_total_bytes += e.bytes;
        items.push_back(e);
        if (budget <= 0) { out_capped = true; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);

    std::sort(items.begin(), items.end(), [](const DiskEntry& a, const DiskEntry& b) {
        return a.bytes > b.bytes;
    });
    return items;
}

// ============================================================================
// Shell Extension ContextMenuHandlers Enumerator
// ============================================================================

struct ShellExtRow {
    std::wstring scope;
    std::wstring name;
    std::wstring reg_path;
    std::wstring clsid;
    bool disabled = false;
};

std::vector<ShellExtRow> scan_context_menu_handlers() {
    std::vector<ShellExtRow> out;
    struct ScopeDef { const wchar_t* label; const wchar_t* subkey; };
    static const ScopeDef kScopes[] = {
        {L"All Files (*)",       L"*\\shellex\\ContextMenuHandlers"},
        {L"Folders",             L"Directory\\shellex\\ContextMenuHandlers"},
        {L"Folder Background",   L"Directory\\Background\\shellex\\ContextMenuHandlers"},
    };
    for (const auto& sc : kScopes) {
        HKEY hk = nullptr;
        if (RegOpenKeyExW(HKEY_CLASSES_ROOT, sc.subkey, 0, native_reg_sam(KEY_READ | KEY_ENUMERATE_SUB_KEYS), &hk) != ERROR_SUCCESS)
            continue;
        wchar_t name[256];
        for (DWORD i = 0; ; ++i) {
            DWORD cch = 255;
            if (RegEnumKeyExW(hk, i, name, &cch, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            std::wstring full = std::wstring(sc.subkey) + L"\\" + name;
            std::wstring clsid = pt_read_sz(HKEY_CLASSES_ROOT, full.c_str(), nullptr);
            ShellExtRow r;
            r.scope = sc.label;
            r.name = name;
            r.reg_path = full;
            r.clsid = clsid;
            r.disabled = (!clsid.empty() && clsid[0] == L'-');
            out.push_back(r);
        }
        RegCloseKey(hk);
    }
    return out;
}

// ============================================================================
// Local User Accounts Enumerator (Dynamic netapi32.dll — zero static imports!)
// ============================================================================

struct LocalUserRow {
    std::wstring username;
    std::wstring role;
    std::wstring status;
    std::wstring comment;
    bool disabled = false;
};

struct W32B_USER_INFO_1 {
    LPWSTR usri1_name;
    LPWSTR usri1_password;
    DWORD  usri1_password_age;
    DWORD  usri1_priv;
    LPWSTR usri1_home_dir;
    LPWSTR usri1_comment;
    DWORD  usri1_flags;
    LPWSTR usri1_script_path;
};

using NetUserEnum_Fn = DWORD(WINAPI*)(LPCWSTR, DWORD, DWORD, LPBYTE*, DWORD, LPDWORD, LPDWORD, LPDWORD);
using NetApiBufferFree_Fn = DWORD(WINAPI*)(LPVOID);

std::vector<LocalUserRow> enumerate_local_users() {
    std::vector<LocalUserRow> out;
    HMODULE hNet = LoadLibraryW(L"netapi32.dll");
    if (hNet) {
        auto fn_enum = reinterpret_cast<NetUserEnum_Fn>(GetProcAddress(hNet, "NetUserEnum"));
        auto fn_free = reinterpret_cast<NetApiBufferFree_Fn>(GetProcAddress(hNet, "NetApiBufferFree"));
        if (fn_enum && fn_free) {
            LPBYTE buf = nullptr;
            DWORD read = 0, total = 0, resume = 0;
            // FILTER_NORMAL_ACCOUNT = 2, MAX_PREFERRED_LENGTH = (DWORD)-1
            DWORD rc = fn_enum(nullptr, 1, 2, &buf, 0xFFFFFFFFUL, &read, &total, &resume);
            if ((rc == 0 || rc == 234) && buf) {
                auto* arr = reinterpret_cast<W32B_USER_INFO_1*>(buf);
                for (DWORD i = 0; i < read; ++i) {
                    LocalUserRow r;
                    r.username = arr[i].usri1_name ? arr[i].usri1_name : L"";
                    r.comment  = arr[i].usri1_comment ? arr[i].usri1_comment : L"";
                    r.disabled = (arr[i].usri1_flags & 0x0002) != 0; // UF_ACCOUNTDISABLE
                    r.status   = r.disabled ? L"Disabled" : L"Enabled";
                    if (arr[i].usri1_priv == 2) r.role = L"Administrator";
                    else if (arr[i].usri1_priv == 0) r.role = L"Guest";
                    else r.role = L"Standard User";
                    out.push_back(r);
                }
                fn_free(buf);
            }
        }
        FreeLibrary(hNet);
    }
    if (out.empty()) {
        wchar_t cur_user[128] = {};
        DWORD sz = 127;
        if (GetUserNameW(cur_user, &sz) && cur_user[0]) {
            out.push_back({cur_user, L"Current User", L"Enabled", L"Active Windows account", false});
        }
    }
    return out;
}

// Simple reusable modal text prompt for Add Local User / Set Password
struct SimplePromptState {
    std::wstring prompt;
    std::wstring value;
    bool password_mode = false;
    bool accepted = false;
    bool closed = false;
    HWND edit = nullptr;
};

LRESULT CALLBACK simple_prompt_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<SimplePromptState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<SimplePromptState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            CreateWindowExW(0, L"STATIC", st->prompt.c_str(), WS_CHILD | WS_VISIBLE,
                14, 14, 370, 22, hwnd, nullptr, cs->hInstance, nullptr);
            DWORD es = WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | (st->password_mode ? ES_PASSWORD : 0);
            st->edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->value.c_str(), es,
                14, 40, 370, 24, hwnd, reinterpret_cast<HMENU>(1001), cs->hInstance, nullptr);
            CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                214, 78, 80, 28, hwnd, reinterpret_cast<HMENU>(IDOK), cs->hInstance, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE,
                304, 78, 80, 28, hwnd, reinterpret_cast<HMENU>(IDCANCEL), cs->hInstance, nullptr);
            apply_font_to_children(hwnd, get_ui_font());
            SetFocus(st->edit);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                wchar_t buf[256] = {};
                GetWindowTextW(st->edit, buf, 255);
                st->value = buf;
                st->accepted = true;
                DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wp) == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (st) st->closed = true;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool prompt_text_modal(HINSTANCE hInst, HWND parent, const wchar_t* title, const wchar_t* prompt, bool password_mode, std::wstring& out_val) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = simple_prompt_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_SimplePromptDlg";
    RegisterClassExW(&wc);

    SimplePromptState st;
    st.prompt = prompt;
    st.password_mode = password_mode;
    if (parent) EnableWindow(parent, FALSE);
    HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, wc.lpszClassName, title,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 412, 152,
        parent, nullptr, hInst, &st);
    center_window(dlg);
    ShowWindow(dlg, SW_SHOW);
    MSG m = {};
    while (!st.closed && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    if (parent) { EnableWindow(parent, TRUE); SetForegroundWindow(parent); }
    if (!st.accepted) return false;
    out_val = st.value;
    return true;
}

// ============================================================================
// Main Applet Window
// ============================================================================

enum PtCtrl {
    ID_PT_TAB = 7301,
    ID_PT_STATUS = 7302,
    ID_PT_MODE = 7303,
    // Tab 0: Disk Space Analyzer
    ID_DS_EDIT_PATH = 7310,
    ID_DS_BROWSE = 7311,
    ID_DS_SCAN = 7312,
    ID_DS_BAR = 7313,
    ID_DS_LV = 7314,
    ID_DS_OPEN = 7315,
    ID_DS_COPY = 7316,
    ID_DS_RECYCLE = 7317,
    // Tab 1: Context Menu Manager & Classic Verbs
    ID_CM_CMD_HERE = 7330,
    ID_CM_COPY_PATH = 7331,
    ID_CM_SHA256 = 7332,
    ID_CM_TAKE_OWN = 7333,
    ID_CM_APPLY = 7334,
    ID_CM_REVERSE = 7335,
    ID_CM_LV_EXT = 7336,
    ID_CM_EXT_TOGGLE = 7337,
    ID_CM_EXT_REF = 7338,
    // Tab 2: Local User Accounts & Auto-Login
    ID_AC_LV = 7350,
    ID_AC_ADD = 7351,
    ID_AC_TOGGLE = 7352,
    ID_AC_PASSWD = 7353,
    ID_AC_AUTOLOGIN_ON = 7354,
    ID_AC_AUTOLOGIN_OFF = 7355,
    ID_AC_NETPLWIZ = 7356,
    ID_AC_REFRESH = 7357,
    ID_AC_LBL_AUTO = 7358,
};

constexpr UINT WM_PT_APPLY_MODE = WM_APP + 53;

struct PtState {
    HINSTANCE hInst = nullptr;
    int init_tab = 0;
    bool simple_mode = true;
    bool is_admin = false;
    UserConfig cfg;

    HWND tab = nullptr, lbl_status = nullptr, btn_mode = nullptr;
    std::vector<HWND> tab0_ctrls, tab1_ctrls, tab1_adv, tab2_ctrls, tab2_adv;

    // Tab 0
    HWND edit_path = nullptr, bar_owner = nullptr, lv_disk = nullptr;
    std::vector<DiskEntry> disk_items;
    ULONGLONG disk_total = 0;

    // Tab 1
    HWND chk_cmd = nullptr, chk_copy = nullptr, chk_sha = nullptr, chk_own = nullptr;
    HWND btn_cm_apply = nullptr, btn_cm_rev = nullptr;
    HWND lv_ext = nullptr;
    std::vector<ShellExtRow> shell_exts;

    // Tab 2
    HWND lv_users = nullptr, lbl_autologin = nullptr;
    std::vector<LocalUserRow> users;
};

bool pt_in_vec(const std::vector<HWND>& v, HWND h) {
    for (HWND x : v) if (x == h) return true;
    return false;
}

void draw_disk_usage_bar(const DRAWITEMSTRUCT* dis, PtState* st) {
    HDC dc = dis->hDC;
    RECT r = dis->rcItem;
    HBRUSH bg = CreateSolidBrush(RGB(232, 238, 246));
    FillRect(dc, &r, bg);
    DeleteObject(bg);

    static const COLORREF kPalette[6] = {
        RGB(29, 111, 209), RGB(16, 138, 86), RGB(217, 119, 6),
        RGB(124, 58, 207), RGB(185, 28, 28), RGB(51, 65, 85)
    };

    int total_w = r.right - r.left - 2;
    int x = r.left + 1;
    if (st && st->disk_total > 0 && !st->disk_items.empty()) {
        size_t top_n = std::min<size_t>(6, st->disk_items.size());
        for (size_t i = 0; i < top_n; ++i) {
            int seg_w = static_cast<int>((static_cast<double>(st->disk_items[i].bytes) /
                                          static_cast<double>(st->disk_total)) * total_w);
            if (seg_w < 3 && st->disk_items[i].bytes > 0) seg_w = 3;
            if (x + seg_w > r.right - 1) seg_w = (r.right - 1) - x;
            if (seg_w <= 0) break;
            RECT sr = {x, r.top + 1, x + seg_w, r.bottom - 1};
            HBRUSH sb = CreateSolidBrush(kPalette[i % 6]);
            FillRect(dc, &sr, sb);
            DeleteObject(sb);
            x += seg_w;
        }
    } else {
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(90, 102, 120));
        HGDIOBJ of = SelectObject(dc, get_ui_font());
        DrawTextW(dc, L"Click 'Scan Now' to visualize largest folders & files", -1,
                  &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, of);
    }

    HPEN pen = CreatePen(PS_SOLID, 1, RGB(180, 194, 212));
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

void apply_pt_mode(PtState* st, HWND hwnd) {
    int cur = TabCtrl_GetCurSel(st->tab);
    for (HWND h : st->tab0_ctrls) ShowWindow(h, (cur == 0) ? SW_SHOW : SW_HIDE);
    for (HWND h : st->tab1_ctrls) {
        bool show = (cur == 1) && (!st->simple_mode || !pt_in_vec(st->tab1_adv, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab2_ctrls) {
        bool show = (cur == 2) && (!st->simple_mode || !pt_in_vec(st->tab2_adv, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }

    RECT tr = {};
    GetWindowRect(st->tab, &tr);
    POINT pt = {tr.left, tr.top};
    ScreenToClient(hwnd, &pt);
    int y0 = pt.y;

    if (st->simple_mode) {
        SetWindowTextW(st->btn_mode, L"Advanced >>");
        SetWindowPos(st->btn_cm_apply, nullptr, 28,  y0 + 198, 192, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_cm_rev,   nullptr, 232, y0 + 198, 224, 34, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->btn_mode, L"Simple View <<");
        SetWindowPos(st->btn_cm_apply, nullptr, 28,  y0 + 218, 192, 32, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_cm_rev,   nullptr, 232, y0 + 218, 224, 32, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void run_disk_scan_ui(PtState* st) {
    wchar_t path_buf[MAX_PATH * 2] = {};
    GetWindowTextW(st->edit_path, path_buf, MAX_PATH * 2 - 1);
    std::wstring root = path_buf;
    if (root.empty()) root = L"C:\\";
    bool capped = false;
    st->disk_items = scan_top_level_disk_usage(root, st->disk_total, capped);
    ListView_DeleteAllItems(st->lv_disk);
    for (size_t i = 0; i < st->disk_items.size(); ++i) {
        const auto& d = st->disk_items[i];
        double pct = (st->disk_total > 0) ? (100.0 * static_cast<double>(d.bytes) / static_cast<double>(st->disk_total)) : 0.0;
        wchar_t pbuf[32];
        swprintf(pbuf, 31, L"%.1f%%", pct);
        lv_add_row(st->lv_disk, {
            d.name,
            d.is_dir ? L"Folder" : L"File",
            fmt_size_pretty(d.bytes),
            pbuf,
            std::to_wstring(d.file_count)
        }, static_cast<LPARAM>(i));
    }
    InvalidateRect(st->bar_owner, nullptr, TRUE);
    std::wstring st_msg = L"Scanned '" + root + L"': " + fmt_size_pretty(st->disk_total) +
                          L" across " + std::to_wstring(st->disk_items.size()) + L" top-level items" +
                          (capped ? L" (fast scan cap reached)." : L".");
    SetWindowTextW(st->lbl_status, st_msg.c_str());
}

void sync_cm_ui(PtState* st) {
    ShellTweakState tw;
    read_context_verbs_from_registry(tw);
    SendMessageW(st->chk_cmd,  BM_SETCHECK, tw.ctx_open_cmd_here ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_copy, BM_SETCHECK, tw.ctx_copy_full_path ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_sha,  BM_SETCHECK, tw.ctx_sha256_hash ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_own,  BM_SETCHECK, tw.ctx_take_ownership ? BST_CHECKED : BST_UNCHECKED, 0);

    ListView_DeleteAllItems(st->lv_ext);
    st->shell_exts = scan_context_menu_handlers();
    for (size_t i = 0; i < st->shell_exts.size(); ++i) {
        const auto& e = st->shell_exts[i];
        lv_add_row(st->lv_ext, {e.name, e.scope, e.disabled ? L"Disabled" : L"Enabled", e.clsid}, static_cast<LPARAM>(i));
    }
}

void refresh_accounts_ui(PtState* st) {
    ListView_DeleteAllItems(st->lv_users);
    st->users = enumerate_local_users();
    for (size_t i = 0; i < st->users.size(); ++i) {
        const auto& u = st->users[i];
        lv_add_row(st->lv_users, {u.username, u.role, u.status, u.comment}, static_cast<LPARAM>(i));
    }
    std::wstring al = pt_read_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"AutoAdminLogon");
    std::wstring defu = pt_read_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"DefaultUserName");
    std::wstring lbl = L"Auto-Login Status: ";
    if (al == L"1" && !defu.empty()) lbl += L"ENABLED for '" + defu + L"'";
    else lbl += L"Disabled (Standard Windows Sign-in Prompt)";
    SetWindowTextW(st->lbl_autologin, lbl.c_str());
}

LRESULT CALLBACK pt_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<PtState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<PtState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->cfg = load_config_file(get_config_path_utf8());
            st->is_admin = (IsUserAnAdmin() != FALSE);
            HWND tip = create_tooltip(st->hInst, hwnd);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 10, 796, 488, hwnd, reinterpret_cast<HMENU>(ID_PT_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. Disk Space Analyzer");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. Context Menu Manager");
            TabCtrl_InsertItem(st->tab, 1, &ti);
            ti.pszText = const_cast<wchar_t*>(L"3. Local Accounts && Auto-Login");
            TabCtrl_InsertItem(st->tab, 2, &ti);

            // ---------------- TAB 0: Disk Space Analyzer ----------------
            auto add0 = [&](HWND h) { st->tab0_ctrls.push_back(h); return h; };
            HWND t0_hdr = add0(CreateWindowExW(0, L"STATIC",
                L"Classic Disk Space Analyzer — find largest folders && files instantly (replaces Storage Sense):",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            wchar_t def_dir[MAX_PATH] = {};
            if (!GetEnvironmentVariableW(L"USERPROFILE", def_dir, MAX_PATH)) wcscpy(def_dir, L"C:\\");
            st->edit_path = add0(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", def_dir,
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 28, 78, 520, 26, hwnd, reinterpret_cast<HMENU>(ID_DS_EDIT_PATH), st->hInst, nullptr));
            HWND b_brw = add0(CreateWindowExW(0, L"BUTTON", L"Browse...", WS_CHILD | WS_VISIBLE,
                556, 77, 102, 28, hwnd, reinterpret_cast<HMENU>(ID_DS_BROWSE), st->hInst, nullptr));
            HWND b_scn = add0(CreateWindowExW(0, L"BUTTON", L"Scan Now",  WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                666, 77, 118, 28, hwnd, reinterpret_cast<HMENU>(ID_DS_SCAN), st->hInst, nullptr));

            st->bar_owner = add0(CreateWindowExW(0, L"BUTTON", L"",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 28, 114, 756, 26, hwnd, reinterpret_cast<HMENU>(ID_DS_BAR), st->hInst, nullptr));

            st->lv_disk = add0(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 148, 756, 286, hwnd, reinterpret_cast<HMENU>(ID_DS_LV), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_disk, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_disk, 0, L"Folder / File Name", 340);
            lv_add_column(st->lv_disk, 1, L"Type", 78);
            lv_add_column(st->lv_disk, 2, L"Size", 118);
            lv_add_column(st->lv_disk, 3, L"% Share", 90);
            lv_add_column(st->lv_disk, 4, L"Files", 108);

            HWND b_open = add0(CreateWindowExW(0, L"BUTTON", L"Open in Explorer",    WS_CHILD | WS_VISIBLE, 28,  444, 152, 32, hwnd, reinterpret_cast<HMENU>(ID_DS_OPEN), st->hInst, nullptr));
            HWND b_copy = add0(CreateWindowExW(0, L"BUTTON", L"Copy Full Path",      WS_CHILD | WS_VISIBLE, 190, 444, 140, 32, hwnd, reinterpret_cast<HMENU>(ID_DS_COPY), st->hInst, nullptr));
            HWND b_rec  = add0(CreateWindowExW(0, L"BUTTON", L"Move to Recycle Bin", WS_CHILD | WS_VISIBLE, 340, 444, 168, 32, hwnd, reinterpret_cast<HMENU>(ID_DS_RECYCLE), st->hInst, nullptr));

            add_tooltip(tip, hwnd, b_brw,  L"Pick any folder or drive (e.g. C:\\, Downloads, AppData) to analyze.");
            add_tooltip(tip, hwnd, b_scn,  L"Scans the selected folder and ranks largest subfolders & files.");
            add_tooltip(tip, hwnd, b_open, L"Opens the selected folder or selects the file in File Explorer.");
            add_tooltip(tip, hwnd, b_copy, L"Copies the full filesystem path of the selected folder or file to the clipboard.");
            add_tooltip(tip, hwnd, b_rec,  L"Safely moves the selected item to the Windows Recycle Bin (undoable!).");

            // ---------------- TAB 1: Context Menu Manager & Classic Verbs ----------------
            auto add1 = [&](HWND h) { st->tab1_ctrls.push_back(h); return h; };
            HWND t1_hdr = add1(CreateWindowExW(0, L"STATIC",
                L"1-Click Reversible Right-Click Classic Verbs && Shell Extension Inspector:",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_cmd = add1(CreateWindowExW(0, L"BUTTON",
                L"Add 'Open Command Prompt Here' to Folder && Folder Background Right-Click Menu (Instant HKCU)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 80, 750, 24, hwnd, reinterpret_cast<HMENU>(ID_CM_CMD_HERE), st->hInst, nullptr));
            st->chk_copy = add1(CreateWindowExW(0, L"BUTTON",
                L"Add 'Copy Full Path' to All Files && Folders Right-Click Menu (Instant HKCU)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 112, 750, 24, hwnd, reinterpret_cast<HMENU>(ID_CM_COPY_PATH), st->hInst, nullptr));
            st->chk_sha = add1(CreateWindowExW(0, L"BUTTON",
                L"Add 'SHA-256 File Hash (certutil)' to Right-Click Menu on All Files (Instant HKCU)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 144, 750, 24, hwnd, reinterpret_cast<HMENU>(ID_CM_SHA256), st->hInst, nullptr));
            st->chk_own = add1(CreateWindowExW(0, L"BUTTON",
                L"Add 'Take Ownership (Admin)' to Files && Folders Right-Click Menu (Advanced)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 176, 750, 24, hwnd, reinterpret_cast<HMENU>(ID_CM_TAKE_OWN), st->hInst, nullptr));

            st->btn_cm_apply = add1(CreateWindowExW(0, L"BUTTON", L"Apply Context Verbs",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 218, 192, 32, hwnd, reinterpret_cast<HMENU>(ID_CM_APPLY), st->hInst, nullptr));
            st->btn_cm_rev = add1(CreateWindowExW(0, L"BUTTON", L"Remove All Win32Bridge Verbs",
                WS_CHILD | WS_VISIBLE, 232, 218, 224, 32, hwnd, reinterpret_cast<HMENU>(ID_CM_REVERSE), st->hInst, nullptr));

            HWND l_ext = add1(CreateWindowExW(0, L"STATIC",
                L"Registered Shell ContextMenuHandlers (Advanced — safe reversible '-' CLSID disable/re-enable):",
                WS_CHILD | WS_VISIBLE, 28, 264, 750, 20, hwnd, nullptr, st->hInst, nullptr));
            st->lv_ext = add1(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 288, 756, 152, hwnd, reinterpret_cast<HMENU>(ID_CM_LV_EXT), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_ext, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_ext, 0, L"Handler Name", 185);
            lv_add_column(st->lv_ext, 1, L"Scope", 145);
            lv_add_column(st->lv_ext, 2, L"Status", 95);
            lv_add_column(st->lv_ext, 3, L"CLSID", 315);

            HWND b_etog = add1(CreateWindowExW(0, L"BUTTON", L"Disable / Re-enable Selected Handler (Admin)",
                WS_CHILD | WS_VISIBLE, 28, 448, 290, 30, hwnd, reinterpret_cast<HMENU>(ID_CM_EXT_TOGGLE), st->hInst, nullptr));
            HWND b_eref = add1(CreateWindowExW(0, L"BUTTON", L"Refresh Handlers",
                WS_CHILD | WS_VISIBLE, 330, 448, 138, 30, hwnd, reinterpret_cast<HMENU>(ID_CM_EXT_REF), st->hInst, nullptr));
            st->tab1_adv = {st->chk_own, l_ext, st->lv_ext, b_etog, b_eref};

            // ---------------- TAB 2: Classic Local User Accounts & Auto-Login ----------------
            auto add2 = [&](HWND h) { st->tab2_ctrls.push_back(h); return h; };
            HWND t2_hdr = add2(CreateWindowExW(0, L"STATIC",
                L"Classic Local User Accounts && Auto-Login Manager (works on Windows Home && Pro):",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));
            st->lbl_autologin = add2(CreateWindowExW(0, L"STATIC", L"Auto-Login Status: Checking...",
                WS_CHILD | WS_VISIBLE, 28, 72, 760, 20, hwnd, reinterpret_cast<HMENU>(ID_AC_LBL_AUTO), st->hInst, nullptr));

            st->lv_users = add2(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 98, 756, 292, hwnd, reinterpret_cast<HMENU>(ID_AC_LV), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_users, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_users, 0, L"Username", 170);
            lv_add_column(st->lv_users, 1, L"Account Type", 130);
            lv_add_column(st->lv_users, 2, L"Status", 105);
            lv_add_column(st->lv_users, 3, L"Description", 335);

            HWND b_uadd = add2(CreateWindowExW(0, L"BUTTON", L"Add Local User...",        WS_CHILD | WS_VISIBLE, 28,  402, 148, 32, hwnd, reinterpret_cast<HMENU>(ID_AC_ADD), st->hInst, nullptr));
            HWND b_upw  = add2(CreateWindowExW(0, L"BUTTON", L"Set Password...",          WS_CHILD | WS_VISIBLE, 186, 402, 136, 32, hwnd, reinterpret_cast<HMENU>(ID_AC_PASSWD), st->hInst, nullptr));
            HWND b_utog = add2(CreateWindowExW(0, L"BUTTON", L"Enable / Disable User",    WS_CHILD | WS_VISIBLE, 332, 402, 162, 32, hwnd, reinterpret_cast<HMENU>(ID_AC_TOGGLE), st->hInst, nullptr));
            HWND b_netp = add2(CreateWindowExW(0, L"BUTTON", L"Open netplwiz",            WS_CHILD | WS_VISIBLE, 504, 402, 132, 32, hwnd, reinterpret_cast<HMENU>(ID_AC_NETPLWIZ), st->hInst, nullptr));
            HWND b_uref = add2(CreateWindowExW(0, L"BUTTON", L"Refresh",                  WS_CHILD | WS_VISIBLE, 646, 402, 138, 32, hwnd, reinterpret_cast<HMENU>(ID_AC_REFRESH), st->hInst, nullptr));

            HWND b_alon  = add2(CreateWindowExW(0, L"BUTTON", L"Enable Auto-Login for Selected User (Admin)", WS_CHILD | WS_VISIBLE, 28, 444, 304, 30, hwnd, reinterpret_cast<HMENU>(ID_AC_AUTOLOGIN_ON), st->hInst, nullptr));
            HWND b_aloff = add2(CreateWindowExW(0, L"BUTTON", L"Disable Auto-Login (Restore Prompt)",         WS_CHILD | WS_VISIBLE, 342, 444, 256, 30, hwnd, reinterpret_cast<HMENU>(ID_AC_AUTOLOGIN_OFF), st->hInst, nullptr));
            st->tab2_adv = {b_utog, b_alon, b_aloff};

            add_tooltip(tip, hwnd, b_uadd, L"Creates a pure offline local Windows account (no Microsoft Account required) via 'net user /add'.");
            add_tooltip(tip, hwnd, b_upw,  L"Changes the password of the selected local account via 'net user'.");
            add_tooltip(tip, hwnd, b_netp, L"Opens the classic Windows User Accounts dialog (netplwiz.exe).");
            add_tooltip(tip, hwnd, b_uref, L"Re-enumerates local Windows user accounts via netapi32.dll.");
            add_tooltip(tip, hwnd, b_alon, L"Configures Winlogon AutoAdminLogon=1 for the selected local user (1-click reversible).");
            add_tooltip(tip, hwnd, b_aloff,L"Removes AutoAdminLogon & DefaultPassword so Windows shows the normal sign-in prompt.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 506, 646, 22, hwnd, reinterpret_cast<HMENU>(ID_PT_STATUS), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>",
                WS_CHILD | WS_VISIBLE, 668, 502, 140, 26, hwnd, reinterpret_cast<HMENU>(ID_PT_MODE), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(t0_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t1_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t2_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(st->lbl_autologin, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            st->simple_mode = st->cfg.simple_mode;
            apply_window_theme(hwnd, st->cfg.theme_mode);
            sync_cm_ui(st);
            refresh_accounts_ui(st);
            TabCtrl_SetCurSel(st->tab, st->init_tab);
            if (st->init_tab == 0) run_disk_scan_ui(st);
            return 0;
        }

        case WM_PT_APPLY_MODE:
            apply_pt_mode(st, hwnd);
            return 0;

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (dis && dis->CtlID == ID_DS_BAR) {
                draw_disk_usage_bar(dis, st);
                return TRUE;
            }
            break;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_PT_TAB && nm->code == TCN_SELCHANGE) {
                apply_pt_mode(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            std::string cap;
            switch (id) {
                case ID_PT_MODE:
                    st->simple_mode = !st->simple_mode;
                    apply_pt_mode(st, hwnd);
                    break;
                case ID_DS_BROWSE: {
                    BROWSEINFOW bi = {};
                    bi.hwndOwner = hwnd;
                    bi.lpszTitle = L"Choose a drive or folder to analyze disk space:";
                    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
                    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
                    if (pidl) {
                        wchar_t p[MAX_PATH] = {};
                        if (SHGetPathFromIDListW(pidl, p)) {
                            SetWindowTextW(st->edit_path, p);
                            run_disk_scan_ui(st);
                        }
                        CoTaskMemFree(pidl);
                    }
                    break;
                }
                case ID_DS_SCAN:
                    run_disk_scan_ui(st);
                    break;
                case ID_DS_OPEN: {
                    int sel = ListView_GetNextItem(st->lv_disk, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->disk_items.size()) {
                        const auto& d = st->disk_items[static_cast<size_t>(sel)];
                        if (d.is_dir) ShellExecuteW(hwnd, L"open", d.full_path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                        else ShellExecuteW(hwnd, L"open", L"explorer.exe", (L"/select,\"" + d.full_path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
                    }
                    break;
                }
                case ID_DS_COPY: {
                    int sel = ListView_GetNextItem(st->lv_disk, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->disk_items.size()) {
                        const std::wstring& p = st->disk_items[static_cast<size_t>(sel)].full_path;
                        if (OpenClipboard(hwnd)) {
                            EmptyClipboard();
                            HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (p.size() + 1) * sizeof(wchar_t));
                            if (hg) {
                                memcpy(GlobalLock(hg), p.c_str(), (p.size() + 1) * sizeof(wchar_t));
                                GlobalUnlock(hg);
                                SetClipboardData(CF_UNICODETEXT, hg);
                            }
                            CloseClipboard();
                            SetWindowTextW(st->lbl_status, (L"Copied path to clipboard: " + p).c_str());
                        }
                    }
                    break;
                }
                case ID_DS_RECYCLE: {
                    int sel = ListView_GetNextItem(st->lv_disk, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->disk_items.size()) {
                        const std::wstring& p = st->disk_items[static_cast<size_t>(sel)].full_path;
                        std::wstring dbl = p;
                        dbl.push_back(L'\0');
                        dbl.push_back(L'\0');
                        SHFILEOPSTRUCTW op = {};
                        op.hwnd = hwnd;
                        op.wFunc = FO_DELETE;
                        op.pFrom = dbl.c_str();
                        op.fFlags = FOF_ALLOWUNDO;
                        if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted) {
                            run_disk_scan_ui(st);
                        }
                    }
                    break;
                }
                case ID_CM_APPLY: {
                    create_auto_safety_snapshot("Before-Context-Menu-Verbs");
                    ShellTweakState tw;
                    tw.ctx_open_cmd_here  = (SendMessageW(st->chk_cmd,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.ctx_copy_full_path = (SendMessageW(st->chk_copy, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.ctx_sha256_hash    = (SendMessageW(st->chk_sha,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.ctx_take_ownership = (SendMessageW(st->chk_own,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    apply_context_verbs_to_registry(tw, nullptr);
                    sync_cm_ui(st);
                    SetWindowTextW(st->lbl_status, L"Applied selected classic right-click verbs cleanly (instant, 100% reversible).");
                    break;
                }
                case ID_CM_REVERSE: {
                    ShellTweakState def;
                    apply_context_verbs_to_registry(def, nullptr);
                    sync_cm_ui(st);
                    SetWindowTextW(st->lbl_status, L"Removed all Win32Bridge custom right-click verbs cleanly.");
                    break;
                }
                case ID_CM_EXT_TOGGLE: {
                    int sel = ListView_GetNextItem(st->lv_ext, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shell_exts.size()) {
                        auto& e = st->shell_exts[static_cast<size_t>(sel)];
                        if (e.clsid.empty()) {
                            SetWindowTextW(st->lbl_status, L"Selected handler uses a non-CLSID key format; skipped for safety.");
                            break;
                        }
                        std::wstring next_clsid = e.disabled ? e.clsid.substr(1) : (L"-" + e.clsid);
                        if (pt_write_sz(HKEY_CLASSES_ROOT, e.reg_path.c_str(), nullptr, next_clsid)) {
                            sync_cm_ui(st);
                            SetWindowTextW(st->lbl_status, (e.disabled ? L"Re-enabled shell handler: " : L"Safely disabled shell handler: " + e.name).c_str());
                        } else {
                            SetWindowTextW(st->lbl_status, L"Administrator rights required to toggle HKCR shell extensions.");
                        }
                    }
                    break;
                }
                case ID_CM_EXT_REF:
                    sync_cm_ui(st);
                    SetWindowTextW(st->lbl_status, L"Refreshed registered right-click shell extensions.");
                    break;
                case ID_AC_ADD: {
                    std::wstring uname, pwd;
                    if (!prompt_text_modal(st->hInst, hwnd, L"Create Local User Account", L"Enter new local Windows username (no spaces):", false, uname) || uname.empty())
                        break;
                    if (!prompt_text_modal(st->hInst, hwnd, L"Set Initial Password", L"Enter password (leave blank for no password):", true, pwd))
                        break;
                    std::wstring net = resolve_native_system_exe(L"net.exe");
                    std::wstring cmd = L"\"" + net + L"\" user \"" + uname + L"\" \"" + pwd + L"\" /add";
                    run_hidden_command_capture(cmd, cap, 6000);
                    refresh_accounts_ui(st);
                    SetWindowTextW(st->lbl_status, (L"Ran 'net user " + uname + L" /add' (Administrator rights required).").c_str());
                    break;
                }
                case ID_AC_PASSWD: {
                    int sel = ListView_GetNextItem(st->lv_users, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->users.size()) break;
                    std::wstring uname = st->users[static_cast<size_t>(sel)].username;
                    std::wstring pwd;
                    if (!prompt_text_modal(st->hInst, hwnd, L"Set Local Account Password",
                                           (L"Enter new password for '" + uname + L"':").c_str(), true, pwd)) break;
                    std::wstring net = resolve_native_system_exe(L"net.exe");
                    run_hidden_command_capture(L"\"" + net + L"\" user \"" + uname + L"\" \"" + pwd + L"\"", cap, 6000);
                    SetWindowTextW(st->lbl_status, (L"Updated password for local user '" + uname + L"' (Admin required).").c_str());
                    break;
                }
                case ID_AC_TOGGLE: {
                    int sel = ListView_GetNextItem(st->lv_users, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->users.size()) break;
                    const auto& u = st->users[static_cast<size_t>(sel)];
                    std::wstring net = resolve_native_system_exe(L"net.exe");
                    std::wstring flag = u.disabled ? L"/active:yes" : L"/active:no";
                    run_hidden_command_capture(L"\"" + net + L"\" user \"" + u.username + L"\" " + flag, cap, 6000);
                    refresh_accounts_ui(st);
                    SetWindowTextW(st->lbl_status, (L"Toggled account status for '" + u.username + L"' (" + flag + L").").c_str());
                    break;
                }
                case ID_AC_AUTOLOGIN_ON: {
                    int sel = ListView_GetNextItem(st->lv_users, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->users.size()) {
                        SetWindowTextW(st->lbl_status, L"Select a local user account first.");
                        break;
                    }
                    std::wstring uname = st->users[static_cast<size_t>(sel)].username;
                    std::wstring pwd;
                    if (!prompt_text_modal(st->hInst, hwnd, L"Enable Windows Auto-Login",
                                           (L"Enter Windows password for '" + uname + L"' (leave blank if none):").c_str(), true, pwd))
                        break;
                    bool ok = pt_write_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"AutoAdminLogon", L"1") &&
                              pt_write_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"DefaultUserName", uname);
                    if (ok) {
                        pt_write_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"DefaultPassword", pwd);
                        refresh_accounts_ui(st);
                        SetWindowTextW(st->lbl_status, (L"Enabled Windows Auto-Login for '" + uname + L"' (reversible with 1 click).").c_str());
                    } else {
                        SetWindowTextW(st->lbl_status, L"Administrator rights required to configure Winlogon AutoAdminLogon.");
                    }
                    break;
                }
                case ID_AC_AUTOLOGIN_OFF: {
                    pt_write_sz(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"AutoAdminLogon", L"0");
                    pt_delete_val(HKEY_LOCAL_MACHINE, kWinlogonHklm, L"DefaultPassword");
                    refresh_accounts_ui(st);
                    SetWindowTextW(st->lbl_status, L"Disabled Auto-Login & cleared DefaultPassword cleanly.");
                    break;
                }
                case ID_AC_NETPLWIZ:
                    launch_shell_command(L"netplwiz.exe");
                    break;
                case ID_AC_REFRESH:
                    refresh_accounts_ui(st);
                    SetWindowTextW(st->lbl_status, L"Refreshed local user accounts.");
                    break;
            }
            return 0;
        }

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

void read_context_verbs_from_registry(ShellTweakState& tw) {
    tw.ctx_open_cmd_here  = pt_key_exists(HKEY_CURRENT_USER, kVerbCmdDir);
    tw.ctx_copy_full_path = pt_key_exists(HKEY_CURRENT_USER, kVerbCopyFile);
    tw.ctx_sha256_hash    = pt_key_exists(HKEY_CURRENT_USER, kVerbSha256);
    tw.ctx_take_ownership = pt_key_exists(HKEY_CURRENT_USER, kVerbTakeOwnFile);
}

void apply_context_verbs_to_registry(const ShellTweakState& tw, bool* out_need_admin) {
    if (out_need_admin) *out_need_admin = false;
    if (tw.ctx_open_cmd_here) {
        install_verb_pair(kVerbCmdDir, L"Open Command Prompt Here", L"cmd.exe /s /k pushd \"%V\"", L"cmd.exe");
        install_verb_pair(kVerbCmdBg,  L"Open Command Prompt Here", L"cmd.exe /s /k pushd \"%V\"", L"cmd.exe");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbCmdDir);
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbCmdBg);
    }

    if (tw.ctx_copy_full_path) {
        install_verb_pair(kVerbCopyFile, L"Copy Full Path", L"cmd.exe /c echo|set /p=\"%1\"|clip", L"shell32.dll,-16763");
        install_verb_pair(kVerbCopyDir,  L"Copy Full Path", L"cmd.exe /c echo|set /p=\"%1\"|clip", L"shell32.dll,-16763");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbCopyFile);
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbCopyDir);
    }

    if (tw.ctx_sha256_hash) {
        install_verb_pair(kVerbSha256, L"SHA-256 File Hash", L"cmd.exe /k certutil -hashfile \"%1\" SHA256", L"shell32.dll,-16771");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbSha256);
    }

    if (tw.ctx_take_ownership) {
        install_verb_pair(kVerbTakeOwnFile, L"Take Ownership (Admin)",
            L"cmd.exe /c takeown /f \"%1\" && icacls \"%1\" /grant administrators:F", L"imageres.dll,-78");
        install_verb_pair(kVerbTakeOwnDir, L"Take Ownership (Admin)",
            L"cmd.exe /c takeown /f \"%1\" /r /d y && icacls \"%1\" /grant administrators:F /t", L"imageres.dll,-78");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbTakeOwnFile);
        reg_delete_tree_compat(HKEY_CURRENT_USER, kVerbTakeOwnDir);
    }
}

int run_applet_powertools(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = pt_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_PowerToolsApplet";
    RegisterClassExW(&wc);

    PtState st;
    st.hInst = hInst;
    st.init_tab = (initial_tab >= 0 && initial_tab <= 2) ? initial_tab : 0;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Disk Space, Context Menu & Local Accounts",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 836, 574, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Disk Space, Context Menu & Local Accounts",
        L"Visual folder-size analyzer, reversible right-click verbs & offline local user manager",
        false);
    SendMessageW(hwnd, WM_PT_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
