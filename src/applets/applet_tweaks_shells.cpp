#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/shells.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

namespace w32b {

namespace {

const wchar_t* kClsidWin11Ctx = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}\\InprocServer32";
const wchar_t* kClsidWin11CtxRoot = L"Software\\Classes\\CLSID\\{86ca1aa0-34aa-4e8b-a509-50c905bae2a2}";
const wchar_t* kExplorerAdv = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
const wchar_t* kExplorerSearch = L"Software\\Microsoft\\Windows\\CurrentVersion\\Search";
const wchar_t* kPoliciesExplorer = L"Software\\Policies\\Microsoft\\Windows\\Explorer";
const wchar_t* kPoliciesPers = L"SOFTWARE\\Policies\\Microsoft\\Windows\\Personalization";
const wchar_t* kPoliciesAI = L"Software\\Policies\\Microsoft\\Windows\\WindowsAI";
const wchar_t* kWinlogonHkcu = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon";

bool read_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD& out_val) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, native_reg_sam(KEY_READ), &hk) != ERROR_SUCCESS) return false;
    DWORD cb = sizeof(out_val), type = 0;
    bool ok = (RegQueryValueExW(hk, name, nullptr, &type, reinterpret_cast<LPBYTE>(&out_val), &cb) == ERROR_SUCCESS &&
               type == REG_DWORD);
    RegCloseKey(hk);
    return ok;
}

bool write_dword(HKEY root, const wchar_t* subkey, const wchar_t* name, DWORD val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    bool ok = (RegSetValueExW(hk, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&val), sizeof(val)) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

std::wstring read_sz(HKEY root, const wchar_t* subkey, const wchar_t* name) {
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

bool write_sz(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(root, subkey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS)
        return false;
    DWORD cb = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    bool ok = (RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

bool reg_key_exists(HKEY root, const wchar_t* subkey) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &hk) == ERROR_SUCCESS) {
        RegCloseKey(hk);
        return true;
    }
    return false;
}

std::wstring expand_env_path_wow64_aware(const std::string& pattern_utf8) {
    if (pattern_utf8.empty()) return {};
    std::wstring pat = utf8_to_wide(pattern_utf8);
    // On 32-bit WOW64, also probe native 64-bit ProgramFiles via %ProgramW6432%
    wchar_t expanded[MAX_PATH * 2] = {};
    if (ExpandEnvironmentStringsW(pat.c_str(), expanded, MAX_PATH * 2) > 0) {
        if (GetFileAttributesW(expanded) != INVALID_FILE_ATTRIBUTES) {
            return expanded;
        }
    }
    if (is_running_under_wow64()) {
        std::wstring alt = pat;
        size_t pos = alt.find(L"%ProgramFiles%");
        if (pos != std::wstring::npos) {
            alt.replace(pos, 14, L"%ProgramW6432%");
            if (ExpandEnvironmentStringsW(alt.c_str(), expanded, MAX_PATH * 2) > 0) {
                if (GetFileAttributesW(expanded) != INVALID_FILE_ATTRIBUTES) {
                    return expanded;
                }
            }
        }
    }
    return {};
}

bool is_process_running_name(const std::string& proc_utf8) {
    if (proc_utf8.empty()) return false;
    std::wstring target = utf8_to_wide(proc_utf8);
    for (auto& c : target) c = static_cast<wchar_t>(towlower(c));

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            std::wstring cur = pe.szExeFile;
            for (auto& c : cur) c = static_cast<wchar_t>(towlower(c));
            if (cur == target) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

void restart_explorer_shell() {
    std::string cap;
    std::wstring tk = resolve_native_system_exe(L"taskkill.exe");
    run_hidden_command_capture(L"\"" + tk + L"\" /F /IM explorer.exe", cap, 5000);
    Sleep(350);
    launch_shell_command(L"explorer.exe");
}

enum TsCtrl {
    ID_TS_TAB = 6101,
    // Tab 0: Classic Tweaks
    ID_TW_CTX_MENU = 6110,
    ID_TW_FILE_EXT = 6111,
    ID_TW_HIDDEN = 6112,
    ID_TW_LOCKSCR = 6113,
    ID_TW_RECALL = 6114,
    ID_TW_BING = 6115,
    ID_TW_CLOCK_SEC = 6116,
    ID_TW_AERO_SHAKE = 6117,
    ID_TW_APPLY = 6118,
    ID_TW_RESTART_EXP = 6119,
    ID_TW_RESET_DEF = 6120,
    // Tab 1: Multi-Shell Bridge
    ID_SH_LIST = 6130,
    ID_SH_CUSTOM_EDIT = 6131,
    ID_SH_CUSTOM_BROWSE = 6132,
    ID_SH_CUSTOM_SAVE = 6133,
    ID_SH_SET_PREF = 6134,
    ID_SH_LAUNCH = 6135,
    ID_SH_SET_LOGIN = 6136,
    ID_SH_RESET_LOGIN = 6137,
    ID_SH_CLASSIC_PROF = 6138,
    ID_SH_WEBSITE = 6139,
    ID_SH_REFRESH = 6140,
    ID_SH_LBL_ACTIVE = 6141,
    ID_TS_STATUS = 6150,
};

struct DetectedShellRow {
    std::string id;
    std::wstring name;
    std::wstring category;
    std::wstring status;
    std::wstring exe_path;
    std::wstring config_args;
    std::wstring website;
    std::wstring description;
    bool installed = false;
    bool running = false;
};

struct TsState {
    HINSTANCE hInst = nullptr;
    int init_tab = 0;
    UserConfig cfg;
    bool simple_mode = true;
    HWND tab = nullptr;
    HWND lbl_status = nullptr;
    HWND btn_mode = nullptr;

    // Tab 0 controls
    std::vector<HWND> tab0_ctrls;
    std::vector<HWND> tab0_adv_ctrls;
    HWND chk_ctx = nullptr;
    HWND chk_ext = nullptr;
    HWND chk_hid = nullptr;
    HWND chk_lock = nullptr;
    HWND chk_recall = nullptr;
    HWND chk_bing = nullptr;
    HWND chk_sec = nullptr;
    HWND chk_shake = nullptr;
    HWND btn_tw_apply = nullptr;
    HWND btn_tw_rexp = nullptr;
    HWND btn_tw_rdef = nullptr;

    // Tab 1 controls
    std::vector<HWND> tab1_ctrls;
    std::vector<HWND> tab1_adv_ctrls;
    HWND lbl_active_shell = nullptr;
    HWND lv_shells = nullptr;
    HWND edit_custom = nullptr;
    HWND btn_sh_launch = nullptr;
    HWND btn_sh_web = nullptr;
    HWND btn_sh_ref = nullptr;
    std::vector<DetectedShellRow> shells;
};

constexpr int ID_TS_MODE_TOGGLE = 7299;
constexpr UINT WM_TS_APPLY_MODE = WM_APP + 92;

void apply_ts_view_mode(TsState* st, HWND hwnd) {
    const int y0 = kProHeaderH;
    int idx = TabCtrl_GetCurSel(st->tab);
    if (idx < 0) idx = 0;

    auto in_vec = [](const std::vector<HWND>& v, HWND h) {
        for (HWND x : v) if (x == h) return true;
        return false;
    };

    for (HWND h : st->tab0_ctrls) {
        bool show = (idx == 0) && (!st->simple_mode || !in_vec(st->tab0_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab1_ctrls) {
        bool show = (idx == 1) && (!st->simple_mode || !in_vec(st->tab1_adv_ctrls, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }

    if (st->simple_mode) {
        SetWindowTextW(st->btn_mode, L"Advanced >>");
        // Compact, spacious Tab 0 (5 safest everyday tweaks)
        SetWindowPos(st->chk_ctx,    nullptr, 28, y0 + 82,  740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ext,    nullptr, 28, y0 + 118, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_hid,    nullptr, 28, y0 + 154, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_recall, nullptr, 28, y0 + 190, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_bing,   nullptr, 28, y0 + 226, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_apply, nullptr, 28,  y0 + 276, 185, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rexp,  nullptr, 224, y0 + 276, 150, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rdef,  nullptr, 386, y0 + 276, 210, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Clean, spacious Tab 1 (detected shells + 3 friendly buttons)
        SetWindowPos(st->lv_shells,     nullptr, 28,  y0 + 92,  764, 326, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_launch, nullptr, 28,  y0 + 432, 185, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_web,    nullptr, 224, y0 + 432, 200, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_ref,    nullptr, 434, y0 + 432, 120, 32,  SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->btn_mode, L"Simple View <<");
        // Full Advanced Tab 0 (all 8 tweaks)
        SetWindowPos(st->chk_ctx,    nullptr, 28, y0 + 82,  740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_ext,    nullptr, 28, y0 + 114, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_hid,    nullptr, 28, y0 + 146, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_lock,   nullptr, 28, y0 + 178, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_recall, nullptr, 28, y0 + 210, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_bing,   nullptr, 28, y0 + 242, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_sec,    nullptr, 28, y0 + 274, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->chk_shake,  nullptr, 28, y0 + 306, 740, 24, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_apply, nullptr, 28,  y0 + 356, 175, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rexp,  nullptr, 214, y0 + 356, 145, 34, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_tw_rdef,  nullptr, 370, y0 + 356, 205, 34, SWP_NOZORDER | SWP_NOACTIVATE);

        // Full Advanced Tab 1 (Custom .exe + HKCU Winlogon Shell + Classic Desktop Profile)
        SetWindowPos(st->lv_shells,     nullptr, 28,  y0 + 92,  764, 240, SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_launch, nullptr, 184, y0 + 378, 152, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_ref,    nullptr, 684, y0 + 378, 108, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
        SetWindowPos(st->btn_sh_web,    nullptr, 378, y0 + 418, 200, 30,  SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void sync_tweaks_ui(TsState* st) {
    ShellTweakState tw = read_shell_tweaks_from_registry();
    SendMessageW(st->chk_ctx,    BM_SETCHECK, tw.classic_context_menu ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_ext,    BM_SETCHECK, tw.show_file_extensions ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_hid,    BM_SETCHECK, tw.show_hidden_files ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_lock,   BM_SETCHECK, tw.disable_lock_screen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_recall, BM_SETCHECK, tw.disable_recall_ai ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_bing,   BM_SETCHECK, tw.disable_bing_start_search ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_sec,    BM_SETCHECK, tw.show_clock_seconds ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st->chk_shake,  BM_SETCHECK, tw.disable_aero_shake ? BST_CHECKED : BST_UNCHECKED, 0);
}

void refresh_shells(TsState* st) {
    ListView_DeleteAllItems(st->lv_shells);
    st->shells.clear();

    int installed_cnt = 0;
    int running_cnt = 0;

    for (const auto& s : known_shells()) {
        DetectedShellRow row;
        row.id = s.id;
        row.name = utf8_to_wide(s.display_name);
        row.category = utf8_to_wide(shell_category_name(s.category));
        row.config_args = utf8_to_wide(s.config_args);
        row.website = utf8_to_wide(s.website);
        row.description = utf8_to_wide(s.description);

        row.exe_path = expand_env_path_wow64_aware(s.probe_path_1);
        if (row.exe_path.empty() && s.probe_path_2 && s.probe_path_2[0]) {
            row.exe_path = expand_env_path_wow64_aware(s.probe_path_2);
        }
        row.installed = !row.exe_path.empty();
        bool proc_is_explorer = (std::string(s.process_name) == "explorer.exe");
        row.running = proc_is_explorer ? (row.installed && is_process_running_name(s.process_name))
                                       : is_process_running_name(s.process_name);

        if (row.running) { row.status = L"RUNNING"; ++running_cnt; ++installed_cnt; }
        else if (row.installed) { row.status = L"Installed"; ++installed_cnt; }
        else { row.status = L"Not Installed"; }

        if (st->cfg.preferred_shell_id == row.id) {
            row.status += L" [Preferred]";
        }

        size_t idx = st->shells.size();
        st->shells.push_back(row);
        lv_add_row(st->lv_shells, {
            row.name,
            row.category,
            row.status,
            row.exe_path.empty() ? L"(Not detected — click Visit Website or browse custom .exe)" : row.exe_path
        }, static_cast<LPARAM>(idx));
    }

    // Add Custom Shell row so ANY third-party shell works!
    {
        DetectedShellRow custom;
        custom.id = "custom";
        custom.name = L"Custom Shell (.exe)";
        custom.category = L"User-Defined Shell";
        custom.exe_path = utf8_to_wide(st->cfg.custom_shell_path);
        custom.installed = !custom.exe_path.empty() &&
                           (GetFileAttributesW(custom.exe_path.c_str()) != INVALID_FILE_ATTRIBUTES);
        custom.status = custom.installed ? L"Configured" : L"Not Set";
        if (st->cfg.preferred_shell_id == "custom") custom.status += L" [Preferred]";
        custom.description = L"Any custom third-party Start Menu, taskbar, or full Windows shell executable.";

        size_t idx = st->shells.size();
        st->shells.push_back(custom);
        lv_add_row(st->lv_shells, {
            custom.name,
            custom.category,
            custom.status,
            custom.exe_path.empty() ? L"(Browse any .exe below to register your own shell)" : custom.exe_path
        }, static_cast<LPARAM>(idx));
    }

    std::wstring login_shell = read_sz(HKEY_CURRENT_USER, kWinlogonHkcu, L"Shell");
    if (login_shell.empty()) login_shell = L"explorer.exe (Windows Default)";
    std::wstring pref = st->cfg.preferred_shell_id.empty() ? L"Auto-Detect" : utf8_to_wide(st->cfg.preferred_shell_id);
    std::wstring summary = L"Preferred Companion Shell: " + pref +
                           L"   |   HKCU Login Shell: " + login_shell +
                           L"   |   Detected: " + std::to_wstring(installed_cnt) +
                           L" (" + std::to_wstring(running_cnt) + L" running)";
    SetWindowTextW(st->lbl_active_shell, summary.c_str());
}

LRESULT CALLBACK ts_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<TsState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<TsState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->cfg = load_config_file(get_config_path_utf8());

            HWND tip = create_tooltip(st->hInst, hwnd);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 10, 796, 488, hwnd, reinterpret_cast<HMENU>(ID_TS_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. Classic Explorer && Win10/11 Tweaks");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. Multi-Shell Companion Bridge (Any Shell)");
            TabCtrl_InsertItem(st->tab, 1, &ti);

            // ---------------- TAB 0: Classic Tweaks ----------------
            auto add0 = [&](HWND h) { st->tab0_ctrls.push_back(h); return h; };
            HWND t0_hdr = add0(CreateWindowExW(0, L"STATIC",
                L"One-click registry tweaks for a fast, classic, zero-bloat Windows desktop (100% reversible):",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            st->chk_ctx    = add0(CreateWindowExW(0, L"BUTTON", L"Restore Classic Right-Click Context Menu on Windows 11 (removes 'Show more options')",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 82, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_CTX_MENU), st->hInst, nullptr));
            st->chk_ext    = add0(CreateWindowExW(0, L"BUTTON", L"Always Show File Name Extensions in File Explorer (.exe, .txt, .png)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 114, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_FILE_EXT), st->hInst, nullptr));
            st->chk_hid    = add0(CreateWindowExW(0, L"BUTTON", L"Show Hidden Files && Folders in File Explorer",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 146, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_HIDDEN), st->hInst, nullptr));
            st->chk_lock   = add0(CreateWindowExW(0, L"BUTTON", L"Disable Windows Lock Screen Curtain (go straight to password prompt — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 178, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_LOCKSCR), st->hInst, nullptr));
            st->chk_recall = add0(CreateWindowExW(0, L"BUTTON", L"Disable Windows Recall AI Screen Snapshots (Privacy Policy)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 210, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_RECALL), st->hInst, nullptr));
            st->chk_bing   = add0(CreateWindowExW(0, L"BUTTON", L"Disable Bing Web Search Suggestions in Windows Start Menu",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 242, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_BING), st->hInst, nullptr));
            st->chk_sec    = add0(CreateWindowExW(0, L"BUTTON", L"Show Seconds in the Taskbar Clock",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 274, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_CLOCK_SEC), st->hInst, nullptr));
            st->chk_shake  = add0(CreateWindowExW(0, L"BUTTON", L"Disable Aero Shake (prevent accidentally minimizing windows when dragging)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 306, 740, 24, hwnd, reinterpret_cast<HMENU>(ID_TW_AERO_SHAKE), st->hInst, nullptr));

            st->btn_tw_apply = add0(CreateWindowExW(0, L"BUTTON", L"Apply Selected Tweaks",
                WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28, 356, 175, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_APPLY), st->hInst, nullptr));
            st->btn_tw_rexp  = add0(CreateWindowExW(0, L"BUTTON", L"Restart Explorer",
                WS_CHILD | WS_VISIBLE, 214, 356, 145, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_RESTART_EXP), st->hInst, nullptr));
            st->btn_tw_rdef  = add0(CreateWindowExW(0, L"BUTTON", L"Reset All to Windows Defaults",
                WS_CHILD | WS_VISIBLE, 370, 356, 205, 34, hwnd, reinterpret_cast<HMENU>(ID_TW_RESET_DEF), st->hInst, nullptr));

            HWND lbl_t0_tip = add0(CreateWindowExW(0, L"STATIC",
                L"Tip: Most Explorer tweaks take effect immediately after clicking 'Restart Explorer'.\r\n"
                L"You can also export all tweaks + protocol routes into a single portable .w32b profile from the Hub.",
                WS_CHILD | WS_VISIBLE, 28, 408, 750, 42, hwnd, nullptr, st->hInst, nullptr));
            st->tab0_adv_ctrls = {st->chk_lock, st->chk_sec, st->chk_shake, lbl_t0_tip};

            add_tooltip(tip, hwnd, st->chk_ctx,    L"Registers the standard HKCU CLSID override so right-click opens the full classic menu directly on Windows 11.");
            add_tooltip(tip, hwnd, st->chk_ext,    L"Prevents disguised files like 'invoice.pdf.exe' by always showing real file extensions.");
            add_tooltip(tip, hwnd, st->chk_hid,    L"Shows hidden folders like AppData and ProgramData in File Explorer.");
            add_tooltip(tip, hwnd, st->chk_lock,   L"Sets NoLockScreen=1 so you don't have to swipe/click away the lock screen before typing your password.");
            add_tooltip(tip, hwnd, st->chk_recall, L"Sets DisableAIDataAnalysis=1 policy to turn off Windows 11 Recall background screenshots.");
            add_tooltip(tip, hwnd, st->chk_bing,   L"Stops Start Menu search from sending local search queries to Bing web search.");
            add_tooltip(tip, hwnd, st->chk_sec,    L"Displays HH:MM:SS on the taskbar clock.");
            add_tooltip(tip, hwnd, st->chk_shake,  L"Stops shaking a window title bar from minimizing all your other open windows.");
            add_tooltip(tip, hwnd, st->btn_tw_apply, L"Write all checked/unchecked tweak settings to the Windows registry.");
            add_tooltip(tip, hwnd, st->btn_tw_rexp,  L"Safely restarts explorer.exe so taskbar and context menu changes appear immediately.");
            add_tooltip(tip, hwnd, st->btn_tw_rdef,  L"Removes all Win32Bridge tweak overrides and restores stock Windows defaults.");

            // ---------------- TAB 1: Multi-Shell Companion Bridge ----------------
            auto add1 = [&](HWND h) { st->tab1_ctrls.push_back(h); return h; };
            HWND t1_hdr = add1(CreateWindowExW(0, L"STATIC",
                L"Works with ANY Shell: Open-Shell, ExplorerPatcher, StartAllBack, Start11, RetroBar, Windhawk, Cairo, Blackbox, LiteStep, or Custom .exe",
                WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP, 28, 46, 764, 20, hwnd, nullptr, st->hInst, nullptr));

            st->lbl_active_shell = add1(CreateWindowExW(0, L"STATIC", L"Scanning shells...",
                WS_CHILD | WS_VISIBLE, 28, 68, 764, 20, hwnd, reinterpret_cast<HMENU>(ID_SH_LBL_ACTIVE), st->hInst, nullptr));

            st->lv_shells = add1(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 92, 764, 240, hwnd, reinterpret_cast<HMENU>(ID_SH_LIST), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_shells, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_shells, 0, L"Shell / Companion", 155);
            lv_add_column(st->lv_shells, 1, L"Category", 145);
            lv_add_column(st->lv_shells, 2, L"Status", 135);
            lv_add_column(st->lv_shells, 3, L"Executable Path", 308);

            // Custom shell registration bar (Advanced)
            HWND lbl_cust = add1(CreateWindowExW(0, L"STATIC", L"Custom Shell .exe:", WS_CHILD | WS_VISIBLE,
                28, 344, 118, 22, hwnd, nullptr, st->hInst, nullptr));
            st->edit_custom = add1(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", utf8_to_wide(st->cfg.custom_shell_path).c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 148, 340, 444, 24,
                hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_EDIT), st->hInst, nullptr));
            HWND b_brw  = add1(CreateWindowExW(0, L"BUTTON", L"Browse .exe...", WS_CHILD | WS_VISIBLE,
                598, 339, 96, 26, hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_BROWSE), st->hInst, nullptr));
            HWND b_csav = add1(CreateWindowExW(0, L"BUTTON", L"Save Custom",   WS_CHILD | WS_VISIBLE,
                700, 339, 92, 26, hwnd, reinterpret_cast<HMENU>(ID_SH_CUSTOM_SAVE), st->hInst, nullptr));

            // Row 1 shell actions
            HWND b_pref       = add1(CreateWindowExW(0, L"BUTTON", L"Set Preferred Shell",     WS_CHILD | WS_VISIBLE, 28, 378, 148, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_SET_PREF), st->hInst, nullptr));
            st->btn_sh_launch = add1(CreateWindowExW(0, L"BUTTON", L"Launch Shell / Config",   WS_CHILD | WS_VISIBLE, 184, 378, 152, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_LAUNCH), st->hInst, nullptr));
            HWND b_login      = add1(CreateWindowExW(0, L"BUTTON", L"Set as HKCU Login Shell", WS_CHILD | WS_VISIBLE, 344, 378, 166, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_SET_LOGIN), st->hInst, nullptr));
            HWND b_rlog       = add1(CreateWindowExW(0, L"BUTTON", L"Reset Login to explorer", WS_CHILD | WS_VISIBLE, 518, 378, 158, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_RESET_LOGIN), st->hInst, nullptr));
            st->btn_sh_ref    = add1(CreateWindowExW(0, L"BUTTON", L"Rescan",                  WS_CHILD | WS_VISIBLE, 684, 378, 108, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_REFRESH), st->hInst, nullptr));

            // Row 2 shell actions
            HWND b_cprof      = add1(CreateWindowExW(0, L"BUTTON", L"Classic Desktop Profile (Safe Start/UWP Guard)...",
                WS_CHILD | WS_VISIBLE, 28, 418, 340, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_CLASSIC_PROF), st->hInst, nullptr));
            st->btn_sh_web    = add1(CreateWindowExW(0, L"BUTTON", L"Open Selected Shell Website",
                WS_CHILD | WS_VISIBLE, 378, 418, 200, 30, hwnd, reinterpret_cast<HMENU>(ID_SH_WEBSITE), st->hInst, nullptr));

            HWND lbl_t1_note  = add1(CreateWindowExW(0, L"STATIC",
                L"Note: Full Shell replacements (Cairo, bbLean, LiteStep, or Custom .exe) can replace explorer.exe per-user via HKCU Winlogon\\Shell without touching other users.",
                WS_CHILD | WS_VISIBLE, 28, 456, 764, 24, hwnd, nullptr, st->hInst, nullptr));
            st->tab1_adv_ctrls = {lbl_cust, st->edit_custom, b_brw, b_csav, b_pref, b_login, b_rlog, b_cprof, lbl_t1_note};

            add_tooltip(tip, hwnd, st->edit_custom, L"Enter or browse to ANY custom Windows shell executable (.exe) you want Win32Bridge to partner with.");
            add_tooltip(tip, hwnd, b_brw,   L"Pick any shell executable (.exe) from your hard drive.");
            add_tooltip(tip, hwnd, b_csav,  L"Save your custom shell path into win32bridge.ini and set it as preferred.");
            add_tooltip(tip, hwnd, b_pref,  L"Mark the selected shell in the list as your preferred companion shell for Win32Bridge.");
            add_tooltip(tip, hwnd, st->btn_sh_launch, L"Start the selected shell or open its configuration window.");
            add_tooltip(tip, hwnd, b_login, L"Sets HKCU\\...\\Winlogon\\Shell to the selected full shell executable for your Windows user account.");
            add_tooltip(tip, hwnd, b_rlog,  L"1-click safety restore: removes the custom HKCU Login Shell override so standard explorer.exe runs at sign-in.");
            add_tooltip(tip, hwnd, st->btn_sh_ref, L"Re-scan installed and running alternative Windows shells.");
            add_tooltip(tip, hwnd, b_cprof, L"Verifies an alternative shell is installed before opening UWP Manager to safely disable StartMenuExperienceHost & ShellExperienceHost.");
            add_tooltip(tip, hwnd, st->btn_sh_web, L"Open the official download/project page for the selected shell in your default browser.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 506, 646, 22, hwnd, reinterpret_cast<HMENU>(ID_TS_STATUS), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>",
                WS_CHILD | WS_VISIBLE, 668, 502, 140, 26, hwnd, reinterpret_cast<HMENU>(ID_TS_MODE_TOGGLE), st->hInst, nullptr);
            add_tooltip(tip, hwnd, st->btn_mode, L"Toggle between Beginner Simple View and Advanced Options (extra tweaks, Custom .exe shell, HKCU Winlogon Shell & Classic Desktop Profile).");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(t0_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t1_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(st->lbl_active_shell, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            st->simple_mode = st->cfg.simple_mode;
            apply_window_theme(hwnd, st->cfg.theme_mode);
            sync_tweaks_ui(st);
            refresh_shells(st);

            TabCtrl_SetCurSel(st->tab, st->init_tab);
            return 0;
        }

        case WM_TS_APPLY_MODE:
            apply_ts_view_mode(st, hwnd);
            return 0;

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_TS_TAB && nm->code == TCN_SELCHANGE) {
                apply_ts_view_mode(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            switch (id) {
                case ID_TS_MODE_TOGGLE:
                    st->simple_mode = !st->simple_mode;
                    apply_ts_view_mode(st, hwnd);
                    break;
                case ID_TW_APPLY: {
                    ShellTweakState tw;
                    tw.classic_context_menu      = (SendMessageW(st->chk_ctx,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_file_extensions      = (SendMessageW(st->chk_ext,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_hidden_files         = (SendMessageW(st->chk_hid,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_lock_screen       = (SendMessageW(st->chk_lock,   BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_recall_ai         = (SendMessageW(st->chk_recall, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_bing_start_search = (SendMessageW(st->chk_bing,   BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.show_clock_seconds        = (SendMessageW(st->chk_sec,    BM_GETCHECK, 0, 0) == BST_CHECKED);
                    tw.disable_aero_shake        = (SendMessageW(st->chk_shake,  BM_GETCHECK, 0, 0) == BST_CHECKED);
                    apply_shell_tweaks_to_registry(tw);
                    SetWindowTextW(st->lbl_status, L"Applied selected registry tweaks. Click 'Restart Explorer' if you changed Context Menu or Clock Seconds.");
                    break;
                }
                case ID_TW_RESTART_EXP:
                    restart_explorer_shell();
                    SetWindowTextW(st->lbl_status, L"Restarted explorer.exe cleanly.");
                    break;
                case ID_TW_RESET_DEF: {
                    ShellTweakState def;
                    def.show_file_extensions = false;
                    apply_shell_tweaks_to_registry(def);
                    sync_tweaks_ui(st);
                    SetWindowTextW(st->lbl_status, L"Reset all Explorer & Win10/11 tweaks to stock Windows defaults.");
                    break;
                }
                case ID_SH_REFRESH:
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Re-scanned installed & running Windows shells.");
                    break;
                case ID_SH_CUSTOM_BROWSE: {
                    wchar_t file_buf[MAX_PATH] = {};
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file_buf;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                    if (GetOpenFileNameW(&ofn)) {
                        SetWindowTextW(st->edit_custom, file_buf);
                    }
                    break;
                }
                case ID_SH_CUSTOM_SAVE: {
                    wchar_t buf[MAX_PATH * 2] = {};
                    GetWindowTextW(st->edit_custom, buf, MAX_PATH * 2 - 1);
                    st->cfg.custom_shell_path = wide_to_utf8(buf);
                    if (!st->cfg.custom_shell_path.empty()) {
                        st->cfg.preferred_shell_id = "custom";
                    }
                    save_config_file(get_config_path_utf8(), st->cfg);
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Saved custom shell executable path to win32bridge.ini.");
                    break;
                }
                case ID_SH_SET_PREF: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size()) {
                        st->cfg.preferred_shell_id = st->shells[static_cast<size_t>(sel)].id;
                        save_config_file(get_config_path_utf8(), st->cfg);
                        refresh_shells(st);
                        SetWindowTextW(st->lbl_status,
                            (L"Set preferred companion shell to: " + st->shells[static_cast<size_t>(sel)].name).c_str());
                    }
                    break;
                }
                case ID_SH_LAUNCH: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size()) {
                        const auto& sh = st->shells[static_cast<size_t>(sel)];
                        if (sh.exe_path.empty()) {
                            SetWindowTextW(st->lbl_status, L"Selected shell is not installed on disk. Click 'Open Selected Shell Website' or browse a custom .exe.");
                        } else {
                            std::wstring cmd = L"\"" + sh.exe_path + L"\"";
                            if (!sh.config_args.empty()) cmd += L" " + sh.config_args;
                            launch_shell_command(cmd);
                            SetWindowTextW(st->lbl_status, (L"Launched: " + cmd).c_str());
                        }
                    }
                    break;
                }
                case ID_SH_SET_LOGIN: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->shells.size()) break;
                    const auto& sh = st->shells[static_cast<size_t>(sel)];
                    if (!sh.installed || sh.exe_path.empty()) {
                        MessageBoxW(hwnd,
                            L"The selected shell executable was not found on this PC.\nInstall it first or pick an existing custom .exe before setting it as your Windows Login Shell.",
                            L"Shell Not Found", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    std::wstring prompt = L"Set HKCU\\...\\Winlogon\\Shell to:\n\n" + sh.exe_path +
                                          L"\n\nThis replaces explorer.exe at sign-in for YOUR user account only.\n"
                                          L"You can restore explorer.exe anytime with 1 click ('Reset Login to explorer').\n\nContinue?";
                    if (MessageBoxW(hwnd, prompt.c_str(), L"Confirm Custom HKCU Login Shell", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        if (write_sz(HKEY_CURRENT_USER, kWinlogonHkcu, L"Shell", sh.exe_path)) {
                            refresh_shells(st);
                            SetWindowTextW(st->lbl_status, (L"HKCU Login Shell set to: " + sh.exe_path).c_str());
                        }
                    }
                    break;
                }
                case ID_SH_RESET_LOGIN: {
                    HKEY hk = nullptr;
                    if (RegOpenKeyExW(HKEY_CURRENT_USER, kWinlogonHkcu, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
                        RegDeleteValueW(hk, L"Shell");
                        RegCloseKey(hk);
                    }
                    refresh_shells(st);
                    SetWindowTextW(st->lbl_status, L"Restored HKCU Login Shell back to stock Windows explorer.exe.");
                    break;
                }
                case ID_SH_CLASSIC_PROF: {
                    bool any_shell = false;
                    std::wstring found_name;
                    for (const auto& sh : st->shells) {
                        if (sh.installed) { any_shell = true; found_name = sh.name; break; }
                    }
                    if (!any_shell) {
                        MessageBoxW(hwnd,
                            L"Safety Guard: No alternative shell (Open-Shell, RetroBar, StartAllBack, Start11, ExplorerPatcher, Cairo, Blackbox, LiteStep, or Custom .exe) is detected yet.\n\n"
                            L"Install or configure ANY alternative shell first so you keep a Start Menu & Taskbar before disabling Windows' UWP StartMenuExperienceHost.",
                            L"Classic Desktop Profile — Shell Required", MB_OK | MB_ICONWARNING);
                        break;
                    }
                    std::wstring msg = L"Detected alternative shell: " + found_name +
                                       L"\n\nSafe to disable UWP StartMenuExperienceHost & ShellExperienceHost! "
                                       L"Opening the UWP Component Manager now so you can disable or rename them with 1-click restore.";
                    MessageBoxW(hwnd, msg.c_str(), L"Classic Desktop Profile Ready", MB_OK | MB_ICONINFORMATION);
                    launch_sibling_exe(L"Win32Bridge.exe", L"--applet uwp");
                    break;
                }
                case ID_SH_WEBSITE: {
                    int sel = ListView_GetNextItem(st->lv_shells, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->shells.size() && !st->shells[static_cast<size_t>(sel)].website.empty()) {
                        launch_default_browser(st->shells[static_cast<size_t>(sel)].website, utf8_to_wide(st->cfg.custom_browser));
                    }
                    break;
                }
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

ShellTweakState read_shell_tweaks_from_registry() {
    ShellTweakState tw;
    tw.classic_context_menu = reg_key_exists(HKEY_CURRENT_USER, kClsidWin11Ctx);

    DWORD v = 1;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"HideFileExt", v)) tw.show_file_extensions = (v == 0);
    v = 2;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"Hidden", v)) tw.show_hidden_files = (v == 1);
    v = 0;
    if (read_dword(HKEY_LOCAL_MACHINE, kPoliciesPers, L"NoLockScreen", v)) tw.disable_lock_screen = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kPoliciesAI, L"DisableAIDataAnalysis", v)) tw.disable_recall_ai = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kPoliciesExplorer, L"DisableSearchBoxSuggestions", v)) tw.disable_bing_start_search = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"ShowSecondsInSystemClock", v)) tw.show_clock_seconds = (v == 1);
    v = 0;
    if (read_dword(HKEY_CURRENT_USER, kExplorerAdv, L"DisallowShaking", v)) tw.disable_aero_shake = (v == 1);
    return tw;
}

void apply_shell_tweaks_to_registry(const ShellTweakState& tw) {
    if (tw.classic_context_menu) {
        write_sz(HKEY_CURRENT_USER, kClsidWin11Ctx, nullptr, L"");
    } else {
        reg_delete_tree_compat(HKEY_CURRENT_USER, kClsidWin11CtxRoot);
    }

    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"HideFileExt", tw.show_file_extensions ? 0 : 1);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"Hidden", tw.show_hidden_files ? 1 : 2);
    write_dword(HKEY_LOCAL_MACHINE, kPoliciesPers, L"NoLockScreen", tw.disable_lock_screen ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kPoliciesAI, L"DisableAIDataAnalysis", tw.disable_recall_ai ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kPoliciesExplorer, L"DisableSearchBoxSuggestions", tw.disable_bing_start_search ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kExplorerSearch, L"BingSearchEnabled", tw.disable_bing_start_search ? 0 : 1);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"ShowSecondsInSystemClock", tw.show_clock_seconds ? 1 : 0);
    write_dword(HKEY_CURRENT_USER, kExplorerAdv, L"DisallowShaking", tw.disable_aero_shake ? 1 : 0);
}

int run_applet_tweaks_shells(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ts_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_TweaksShellsApplet";
    RegisterClassExW(&wc);

    TsState st;
    st.hInst = hInst;
    st.init_tab = (initial_tab == 1) ? 1 : 0;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Classic Tweaks & Multi-Shell Companion Bridge",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 836, 574, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Classic Tweaks & Multi-Shell Bridge",
        L"Reversible Explorer tweaks + companion bridge for 9 third-party shells & custom .exe",
        false);
    SendMessageW(hwnd, WM_TS_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
