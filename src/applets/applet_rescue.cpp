#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/profile.h"
#include "w32b/registry.h"
#include "w32b/snapshot.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Minimal srrestoreptapi.h structures so we dynamically load srclient.dll with zero static imports
#pragma pack(push, 1)
struct W32B_RESTOREPOINTINFOW {
    DWORD dwEventType;
    DWORD dwRestorePtType;
    INT64 llSequenceNumber;
    WCHAR szDescription[256];
};
struct W32B_STATEMGRSTATUS {
    DWORD nStatus;
    INT64 llSequenceNumber;
};
#pragma pack(pop)

using SRSetRestorePointW_Fn = BOOL(WINAPI*)(W32B_RESTOREPOINTINFOW*, W32B_STATEMGRSTATUS*);

std::wstring expand_env_w(const wchar_t* pat) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = ExpandEnvironmentStringsW(pat, buf, MAX_PATH * 2 - 1);
    if (n == 0 || n >= MAX_PATH * 2) return {};
    return buf;
}

ULONGLONG delete_files_in_dir(const std::wstring& dir, const wchar_t* glob_pat, int& out_deleted_count) {
    if (dir.empty()) return 0;
    ULONGLONG freed = 0;
    std::wstring pat = dir + L"\\" + glob_pat;
    WIN32_FIND_DATAW fd = {};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        std::wstring full = dir + L"\\" + fd.cFileName;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            freed += delete_files_in_dir(full, L"*", out_deleted_count);
            RemoveDirectoryW(full.c_str());
        } else {
            ULARGE_INTEGER sz;
            sz.LowPart = fd.nFileSizeLow;
            sz.HighPart = fd.nFileSizeHigh;
            if (DeleteFileW(full.c_str())) {
                freed += sz.QuadPart;
                ++out_deleted_count;
            }
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return freed;
}

bool control_service_simple(const wchar_t* svc_name, bool start) {
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, start ? SERVICE_START : SERVICE_STOP);
    bool ok = false;
    if (svc) {
        if (start) {
            ok = (StartServiceW(svc, 0, nullptr) != FALSE || GetLastError() == ERROR_SERVICE_ALREADY_RUNNING);
        } else {
            SERVICE_STATUS st = {};
            ok = (ControlService(svc, SERVICE_CONTROL_STOP, &st) != FALSE || GetLastError() == ERROR_SERVICE_NOT_ACTIVE);
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return ok;
}

enum RescueCtrl {
    ID_R_TAB = 7201,
    ID_R_STATUS = 7202,
    ID_R_MODE = 7203,
    // Tab 0: Rescue & Cache Cleaner
    ID_R_ICON_CACHE = 7210,
    ID_R_SPOOLER = 7211,
    ID_R_TEMP_CLEAN = 7212,
    ID_R_NET_RESET = 7213,
    ID_R_RESTORE_PT = 7214,
    ID_R_SFC = 7215,
    ID_R_DISM = 7216,
    ID_R_LOG = 7217,
    ID_R_ADMIN = 7218,
    // Tab 1: Snapshots & Rollback
    ID_R_LV_SNAPS = 7230,
    ID_R_SNAP_NOW = 7231,
    ID_R_SNAP_ROLLBACK = 7232,
    ID_R_SNAP_OPEN_DIR = 7233,
    ID_R_SNAP_DELETE = 7234,
    ID_R_SNAP_REFRESH = 7235,
};

constexpr UINT WM_RESCUE_APPLY_MODE = WM_APP + 52;

struct RescueState {
    HINSTANCE hInst = nullptr;
    int init_tab = 0;
    bool simple_mode = true;
    bool is_admin = false;
    UserConfig cfg;

    HWND tab = nullptr, lbl_status = nullptr, btn_mode = nullptr;
    std::vector<HWND> tab0_ctrls, tab0_adv;
    std::vector<HWND> tab1_ctrls;

    HWND edit_log = nullptr;
    HWND lv_snaps = nullptr;
    std::vector<SnapshotMeta> snaps;
};

bool r_in_vec(const std::vector<HWND>& v, HWND h) {
    for (HWND x : v) if (x == h) return true;
    return false;
}

void append_log(RescueState* st, const std::wstring& line) {
    if (!st || !st->edit_log) return;
    int len = GetWindowTextLengthW(st->edit_log);
    SendMessageW(st->edit_log, EM_SETSEL, static_cast<WPARAM>(len), static_cast<LPARAM>(len));
    std::wstring txt = line + L"\r\n";
    SendMessageW(st->edit_log, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(txt.c_str()));
}

void apply_rescue_mode(RescueState* st, HWND hwnd) {
    int cur = TabCtrl_GetCurSel(st->tab);
    for (HWND h : st->tab0_ctrls) {
        bool show = (cur == 0) && (!st->simple_mode || !r_in_vec(st->tab0_adv, h));
        ShowWindow(h, show ? SW_SHOW : SW_HIDE);
    }
    for (HWND h : st->tab1_ctrls) {
        ShowWindow(h, (cur == 1) ? SW_SHOW : SW_HIDE);
    }

    RECT tr = {};
    GetWindowRect(st->tab, &tr);
    POINT pt = {tr.left, tr.top};
    ScreenToClient(hwnd, &pt);
    int y0 = pt.y;

    if (st->simple_mode) {
        SetWindowTextW(st->btn_mode, L"Advanced >>");
        SetWindowPos(st->edit_log, nullptr, 28, y0 + 186, 760, 284, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        SetWindowTextW(st->btn_mode, L"Simple View <<");
        SetWindowPos(st->edit_log, nullptr, 28, y0 + 236, 760, 234, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(hwnd, nullptr, TRUE);
}

void refresh_snapshots_ui(RescueState* st) {
    ListView_DeleteAllItems(st->lv_snaps);
    st->snaps = list_snapshot_bundles(get_snapshots_dir_utf8());
    for (size_t i = 0; i < st->snaps.size(); ++i) {
        lv_add_row(st->lv_snaps, {
            utf8_to_wide(st->snaps[i].timestamp),
            utf8_to_wide(st->snaps[i].label),
            utf8_to_wide(st->snaps[i].filename)
        }, static_cast<LPARAM>(i));
    }
}

LRESULT CALLBACK rescue_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<RescueState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<RescueState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            st->cfg = load_config_file(get_config_path_utf8());
            st->is_admin = (IsUserAnAdmin() != FALSE);
            HWND tip = create_tooltip(st->hInst, hwnd);

            st->tab = CreateWindowExW(0, WC_TABCONTROLW, L"",
                WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
                12, 10, 796, 488, hwnd, reinterpret_cast<HMENU>(ID_R_TAB), st->hInst, nullptr);
            TCITEMW ti = {};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(L"1. 1-Click Rescue && Cache Cleaner");
            TabCtrl_InsertItem(st->tab, 0, &ti);
            ti.pszText = const_cast<wchar_t*>(L"2. Snapshots && Rollback History");
            TabCtrl_InsertItem(st->tab, 1, &ti);

            // ---------------- TAB 0: 1-Click Rescue & Cache Cleaner ----------------
            auto add0 = [&](HWND h) { st->tab0_ctrls.push_back(h); return h; };
            HWND t0_hdr = add0(CreateWindowExW(0, L"STATIC",
                L"1-Click Windows Maintenance, Cache Cleaners && Safe System Rescue:",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            // Row 1 (Simple View — 4 everyday rescues)
            HWND b_icon  = add0(CreateWindowExW(0, L"BUTTON", L"Rebuild Icon && Thumb Cache",  WS_CHILD | WS_VISIBLE, 28,  82, 184, 34, hwnd, reinterpret_cast<HMENU>(ID_R_ICON_CACHE), st->hInst, nullptr));
            HWND b_spool = add0(CreateWindowExW(0, L"BUTTON", L"Reset Print Spooler && Jobs",  WS_CHILD | WS_VISIBLE, 220, 82, 184, 34, hwnd, reinterpret_cast<HMENU>(ID_R_SPOOLER), st->hInst, nullptr));
            HWND b_temp  = add0(CreateWindowExW(0, L"BUTTON", L"Clean Temp && Shader Cache",   WS_CHILD | WS_VISIBLE, 412, 82, 184, 34, hwnd, reinterpret_cast<HMENU>(ID_R_TEMP_CLEAN), st->hInst, nullptr));
            HWND b_net   = add0(CreateWindowExW(0, L"BUTTON", L"Reset Network Stack",          WS_CHILD | WS_VISIBLE, 604, 82, 184, 34, hwnd, reinterpret_cast<HMENU>(ID_R_NET_RESET), st->hInst, nullptr));

            HWND b_rp    = add0(CreateWindowExW(0, L"BUTTON", L"Create System Restore Point",  WS_CHILD | WS_VISIBLE, 28,  128, 200, 32, hwnd, reinterpret_cast<HMENU>(ID_R_RESTORE_PT), st->hInst, nullptr));
            HWND b_admin = nullptr;
            if (!st->is_admin) {
                b_admin = add0(CreateWindowExW(0, L"BUTTON", L"Restart as Admin (UAC)", WS_CHILD | WS_VISIBLE,
                    604, 128, 184, 32, hwnd, reinterpret_cast<HMENU>(ID_R_ADMIN), st->hInst, nullptr));
                add_tooltip(tip, hwnd, b_admin, L"Relaunches Rescue & Snapshots with Administrator rights for Print Spooler, Restore Point, SFC, and DISM.");
            }

            // Row 2 (Advanced View — SFC & DISM repair)
            HWND l_adv = add0(CreateWindowExW(0, L"STATIC", L"Advanced Deep System Integrity Repair (Admin — opens/logs native Windows tools):",
                WS_CHILD | WS_VISIBLE, 28, 170, 500, 20, hwnd, nullptr, st->hInst, nullptr));
            HWND b_sfc  = add0(CreateWindowExW(0, L"BUTTON", L"Run sfc /scannow",        WS_CHILD | WS_VISIBLE, 28,  194, 184, 32, hwnd, reinterpret_cast<HMENU>(ID_R_SFC), st->hInst, nullptr));
            HWND b_dism = add0(CreateWindowExW(0, L"BUTTON", L"Run DISM /RestoreHealth", WS_CHILD | WS_VISIBLE, 222, 194, 204, 32, hwnd, reinterpret_cast<HMENU>(ID_R_DISM), st->hInst, nullptr));
            st->tab0_adv = {l_adv, b_sfc, b_dism};

            st->edit_log = add0(CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                L"Ready. Choose any 1-click rescue action above to run it safely and view output here.\r\n",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY | WS_VSCROLL,
                28, 236, 760, 234, hwnd, reinterpret_cast<HMENU>(ID_R_LOG), st->hInst, nullptr));

            add_tooltip(tip, hwnd, b_icon,  L"Clears corrupted Explorer iconcache_*.db & thumbcache_*.db files and restarts Explorer cleanly.");
            add_tooltip(tip, hwnd, b_spool, L"Stops Windows Print Spooler, clears stuck print queue files in System32\\spool\\PRINTERS, and restarts Spooler.");
            add_tooltip(tip, hwnd, b_temp,  L"Safely cleans %TEMP% and DirectX / NVIDIA / AMD GPU shader caches and reports exact MB freed.");
            add_tooltip(tip, hwnd, b_net,   L"Flushes DNS, resets Winsock, and resets TCP/IP stack to repair broken internet connectivity.");
            add_tooltip(tip, hwnd, b_rp,    L"Creates a genuine Windows System Restore Point via srclient.dll (SRSetRestorePointW) before making big changes.");
            add_tooltip(tip, hwnd, b_sfc,   L"Launches Windows System File Checker (sfc /scannow) in a visible console to repair corrupted system files.");
            add_tooltip(tip, hwnd, b_dism,  L"Launches DISM /Online /Cleanup-Image /RestoreHealth in a visible console to repair the Windows component store.");

            // ---------------- TAB 1: Snapshots & Rollback History ----------------
            auto add1 = [&](HWND h) { st->tab1_ctrls.push_back(h); return h; };
            HWND t1_hdr = add1(CreateWindowExW(0, L"STATIC",
                L"Automatic && Manual .w32b Safety Snapshots — Roll Back Your Settings & Tweaks in 1 Click:",
                WS_CHILD | WS_VISIBLE, 28, 48, 760, 22, hwnd, nullptr, st->hInst, nullptr));

            st->lv_snaps = add1(CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                28, 82, 760, 326, hwnd, reinterpret_cast<HMENU>(ID_R_LV_SNAPS), st->hInst, nullptr));
            ListView_SetExtendedListViewStyle(st->lv_snaps, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_snaps, 0, L"Timestamp", 160);
            lv_add_column(st->lv_snaps, 1, L"Snapshot Reason / Label", 290);
            lv_add_column(st->lv_snaps, 2, L"Bundle File (.w32b)", 295);

            HWND b_snew = add1(CreateWindowExW(0, L"BUTTON", L"Create Snapshot Now",          WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 28,  422, 168, 34, hwnd, reinterpret_cast<HMENU>(ID_R_SNAP_NOW), st->hInst, nullptr));
            HWND b_srb  = add1(CreateWindowExW(0, L"BUTTON", L"Roll Back Selected (1-Click)", WS_CHILD | WS_VISIBLE, 206, 422, 198, 34, hwnd, reinterpret_cast<HMENU>(ID_R_SNAP_ROLLBACK), st->hInst, nullptr));
            HWND b_sdir = add1(CreateWindowExW(0, L"BUTTON", L"Open Snapshots Folder",        WS_CHILD | WS_VISIBLE, 414, 422, 158, 34, hwnd, reinterpret_cast<HMENU>(ID_R_SNAP_OPEN_DIR), st->hInst, nullptr));
            HWND b_sdel = add1(CreateWindowExW(0, L"BUTTON", L"Delete",                       WS_CHILD | WS_VISIBLE, 582, 422, 96,  34, hwnd, reinterpret_cast<HMENU>(ID_R_SNAP_DELETE), st->hInst, nullptr));
            HWND b_sref = add1(CreateWindowExW(0, L"BUTTON", L"Refresh",                      WS_CHILD | WS_VISIBLE, 688, 422, 100, 34, hwnd, reinterpret_cast<HMENU>(ID_R_SNAP_REFRESH), st->hInst, nullptr));

            add_tooltip(tip, hwnd, b_snew, L"Captures your current Win32Bridge config, Explorer tweaks, Win11 fixes, I/O tweaks, GPU/Update settings & context verbs into a timestamped .w32b snapshot.");
            add_tooltip(tip, hwnd, b_srb,  L"Restores your system settings, tweaks, and Win32Bridge config directly from the selected snapshot.");
            add_tooltip(tip, hwnd, b_sdir, L"Opens the snapshots folder in File Explorer so you can copy .w32b bundles to a USB drive.");
            add_tooltip(tip, hwnd, b_sdel, L"Deletes the selected snapshot file from disk.");
            add_tooltip(tip, hwnd, b_sref, L"Re-scans the snapshots folder.");

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 506, 646, 22, hwnd, reinterpret_cast<HMENU>(ID_R_STATUS), st->hInst, nullptr);
            st->btn_mode = CreateWindowExW(0, L"BUTTON", L"Advanced >>",
                WS_CHILD | WS_VISIBLE, 668, 502, 140, 26, hwnd, reinterpret_cast<HMENU>(ID_R_MODE), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(t0_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(t1_hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            st->simple_mode = st->cfg.simple_mode;
            apply_window_theme(hwnd, st->cfg.theme_mode);
            refresh_snapshots_ui(st);
            TabCtrl_SetCurSel(st->tab, st->init_tab);
            return 0;
        }

        case WM_RESCUE_APPLY_MODE:
            apply_rescue_mode(st, hwnd);
            return 0;

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_R_TAB && nm->code == TCN_SELCHANGE) {
                apply_rescue_mode(st, hwnd);
            }
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            std::string cap;
            switch (id) {
                case ID_R_MODE:
                    st->simple_mode = !st->simple_mode;
                    apply_rescue_mode(st, hwnd);
                    break;
                case ID_R_ADMIN:
                    ShellExecuteW(hwnd, L"runas", get_exe_path().c_str(), L"--applet rescue", nullptr, SW_SHOWNORMAL);
                    DestroyWindow(hwnd);
                    break;
                case ID_R_ICON_CACHE: {
                    append_log(st, L"[Icon & Thumbnail Cache] Restarting Explorer and clearing iconcache_*.db / thumbcache_*.db...");
                    std::wstring tk = resolve_native_system_exe(L"taskkill.exe");
                    run_hidden_command_capture(L"\"" + tk + L"\" /F /IM explorer.exe", cap, 4000);
                    Sleep(300);
                    int cnt = 0;
                    std::wstring exp_dir = expand_env_w(L"%LOCALAPPDATA%\\Microsoft\\Windows\\Explorer");
                    ULONGLONG freed = delete_files_in_dir(exp_dir, L"iconcache_*.db", cnt);
                    freed += delete_files_in_dir(exp_dir, L"thumbcache_*.db", cnt);
                    std::wstring legacy = expand_env_w(L"%LOCALAPPDATA%\\IconCache.db");
                    if (!legacy.empty() && DeleteFileW(legacy.c_str())) ++cnt;
                    launch_shell_command(L"explorer.exe");
                    wchar_t msgbuf[160];
                    swprintf(msgbuf, 159, L"Done! Removed %d cache files (%.2f MB freed) and restarted explorer.exe.",
                             cnt, static_cast<double>(freed) / (1024.0 * 1024.0));
                    append_log(st, msgbuf);
                    SetWindowTextW(st->lbl_status, msgbuf);
                    break;
                }
                case ID_R_SPOOLER: {
                    append_log(st, L"[Print Spooler] Stopping Spooler service and clearing stuck print jobs...");
                    control_service_simple(L"Spooler", false);
                    Sleep(300);
                    int cnt = 0;
                    std::wstring sp_dir = expand_env_w(L"%SystemRoot%\\System32\\spool\\PRINTERS");
                    ULONGLONG freed = delete_files_in_dir(sp_dir, L"*", cnt);
                    bool started = control_service_simple(L"Spooler", true);
                    wchar_t msgbuf[192];
                    swprintf(msgbuf, 191, L"Cleared %d stuck print queue file(s) (%.2f MB). Spooler restart: %s.",
                             cnt, static_cast<double>(freed) / (1024.0 * 1024.0),
                             started ? L"OK" : L"Requires Admin");
                    append_log(st, msgbuf);
                    SetWindowTextW(st->lbl_status, msgbuf);
                    break;
                }
                case ID_R_TEMP_CLEAN: {
                    append_log(st, L"[Cache Cleaner] Cleaning %TEMP% and DirectX / NVIDIA / AMD GPU shader caches...");
                    int cnt = 0;
                    ULONGLONG freed = 0;
                    freed += delete_files_in_dir(expand_env_w(L"%TEMP%"), L"*", cnt);
                    freed += delete_files_in_dir(expand_env_w(L"%LOCALAPPDATA%\\D3DSCache"), L"*", cnt);
                    freed += delete_files_in_dir(expand_env_w(L"%LOCALAPPDATA%\\NVIDIA\\DXCache"), L"*", cnt);
                    freed += delete_files_in_dir(expand_env_w(L"%LOCALAPPDATA%\\AMD\\DxCache"), L"*", cnt);
                    wchar_t msgbuf[180];
                    swprintf(msgbuf, 179, L"Cleanup complete! Deleted %d temp/shader files (%.2f MB freed; in-use files safely skipped).",
                             cnt, static_cast<double>(freed) / (1024.0 * 1024.0));
                    append_log(st, msgbuf);
                    SetWindowTextW(st->lbl_status, msgbuf);
                    break;
                }
                case ID_R_NET_RESET: {
                    append_log(st, L"[Network Reset] Running ipconfig /flushdns, netsh winsock reset, netsh int ip reset...");
                    std::wstring ipcfg = resolve_native_system_exe(L"ipconfig.exe");
                    std::wstring netsh = resolve_native_system_exe(L"netsh.exe");
                    run_hidden_command_capture(L"\"" + ipcfg + L"\" /flushdns", cap, 5000);
                    append_log(st, L"  - ipconfig /flushdns: done.");
                    run_hidden_command_capture(L"\"" + netsh + L"\" winsock reset", cap, 6000);
                    append_log(st, L"  - netsh winsock reset: done.");
                    run_hidden_command_capture(L"\"" + netsh + L"\" int ip reset", cap, 6000);
                    append_log(st, L"  - netsh int ip reset: done. Restart Windows once to finalize.");
                    SetWindowTextW(st->lbl_status, L"Network stack reset commands completed.");
                    break;
                }
                case ID_R_RESTORE_PT: {
                    std::wstring out_msg;
                    bool ok = create_windows_restore_point(L"Win32Bridge Safety Checkpoint", out_msg);
                    append_log(st, std::wstring(ok ? L"[Restore Point OK] " : L"[Restore Point Info] ") + out_msg);
                    SetWindowTextW(st->lbl_status, out_msg.c_str());
                    break;
                }
                case ID_R_SFC: {
                    append_log(st, L"[SFC] Launching 'cmd.exe /k sfc /scannow' in console window...");
                    std::wstring cmd = resolve_native_system_exe(L"cmd.exe");
                    ShellExecuteW(hwnd, st->is_admin ? L"open" : L"runas", cmd.c_str(), L"/k sfc /scannow", nullptr, SW_SHOWNORMAL);
                    SetWindowTextW(st->lbl_status, L"Launched sfc /scannow in Administrator console.");
                    break;
                }
                case ID_R_DISM: {
                    append_log(st, L"[DISM] Launching 'cmd.exe /k DISM /Online /Cleanup-Image /RestoreHealth'...");
                    std::wstring cmd = resolve_native_system_exe(L"cmd.exe");
                    ShellExecuteW(hwnd, st->is_admin ? L"open" : L"runas", cmd.c_str(),
                                  L"/k DISM /Online /Cleanup-Image /RestoreHealth", nullptr, SW_SHOWNORMAL);
                    SetWindowTextW(st->lbl_status, L"Launched DISM /RestoreHealth in Administrator console.");
                    break;
                }
                case ID_R_SNAP_NOW: {
                    create_auto_safety_snapshot("Manual-Checkpoint");
                    refresh_snapshots_ui(st);
                    SetWindowTextW(st->lbl_status, L"Saved new timestamped .w32b safety snapshot.");
                    break;
                }
                case ID_R_SNAP_ROLLBACK: {
                    int sel = ListView_GetNextItem(st->lv_snaps, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->snaps.size()) {
                        SetWindowTextW(st->lbl_status, L"Select a snapshot in the list first.");
                        break;
                    }
                    const auto& snap = st->snaps[static_cast<size_t>(sel)];
                    std::wstring prompt = L"Roll back all Win32Bridge settings, Explorer tweaks, Win11 fixes, I/O tweaks, GPU/Update policies, and context verbs to:\n\n" +
                                          utf8_to_wide(snap.timestamp) + L"  —  " + utf8_to_wide(snap.label) + L"\n\nContinue?";
                    if (MessageBoxW(hwnd, prompt.c_str(), L"Confirm 1-Click Snapshot Rollback", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        PortableProfile prof;
                        if (load_portable_profile_file(snap.full_path, prof)) {
                            save_config_file(get_config_path_utf8(), prof.config);
                            apply_shell_tweaks_to_registry(prof.tweaks);
                            SetWindowTextW(st->lbl_status, (L"Rolled back cleanly to snapshot: " + utf8_to_wide(snap.label)).c_str());
                            MessageBoxW(hwnd, L"Snapshot rollback applied cleanly!\nRestart Explorer or Windows if you changed kernel/NTFS settings.",
                                        L"Rollback Complete", MB_OK | MB_ICONINFORMATION);
                        }
                    }
                    break;
                }
                case ID_R_SNAP_OPEN_DIR: {
                    std::wstring dir = utf8_to_wide(get_snapshots_dir_utf8());
                    CreateDirectoryW(dir.c_str(), nullptr);
                    ShellExecuteW(hwnd, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    break;
                }
                case ID_R_SNAP_DELETE: {
                    int sel = ListView_GetNextItem(st->lv_snaps, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->snaps.size()) {
                        if (delete_snapshot_bundle(st->snaps[static_cast<size_t>(sel)].full_path)) {
                            refresh_snapshots_ui(st);
                            SetWindowTextW(st->lbl_status, L"Deleted selected snapshot.");
                        }
                    }
                    break;
                }
                case ID_R_SNAP_REFRESH:
                    refresh_snapshots_ui(st);
                    SetWindowTextW(st->lbl_status, L"Refreshed snapshot history.");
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

std::string get_snapshots_dir_utf8() {
    std::string cfg_path = get_config_path_utf8();
    size_t slash = cfg_path.find_last_of("\\/");
    std::string dir = (slash == std::string::npos) ? "." : cfg_path.substr(0, slash);
    return dir + "\\snapshots";
}

void create_auto_safety_snapshot(const std::string& label) {
    PortableProfile prof;
    prof.config = load_config_file(get_config_path_utf8());
    prof.tweaks = read_shell_tweaks_from_registry();
    save_snapshot_bundle(get_snapshots_dir_utf8(), label, prof);
}

bool create_windows_restore_point(const std::wstring& description, std::wstring& out_msg) {
    HMODULE hSr = LoadLibraryW(L"srclient.dll");
    if (!hSr) {
        out_msg = L"srclient.dll not available on this Windows installation.";
        return false;
    }
    auto fn = reinterpret_cast<SRSetRestorePointW_Fn>(GetProcAddress(hSr, "SRSetRestorePointW"));
    if (!fn) {
        FreeLibrary(hSr);
        out_msg = L"SRSetRestorePointW entry point not found.";
        return false;
    }
    W32B_RESTOREPOINTINFOW info = {};
    info.dwEventType = 100;     // BEGIN_SYSTEM_CHANGE
    info.dwRestorePtType = 12;  // MODIFY_SETTINGS
    wcsncpy(info.szDescription, description.c_str(), 255);
    W32B_STATEMGRSTATUS stat = {};
    BOOL ok = fn(&info, &stat);
    if (ok) {
        info.dwEventType = 101; // END_SYSTEM_CHANGE
        info.llSequenceNumber = stat.llSequenceNumber;
        fn(&info, &stat);
        out_msg = L"Created Windows System Restore Point cleanly (Sequence #" + std::to_wstring(stat.llSequenceNumber) + L").";
    } else if (stat.nStatus == ERROR_ACCESS_DENIED) {
        out_msg = L"Administrator rights required to create a System Restore Point (click 'Restart as Admin (UAC)').";
    } else if (stat.nStatus == ERROR_SERVICE_DISABLED) {
        out_msg = L"Windows System Protection is currently turned off for drive C: (enable in sysdm.cpl -> System Protection).";
    } else {
        out_msg = L"SRSetRestorePointW returned status code " + std::to_wstring(stat.nStatus) + L".";
    }
    FreeLibrary(hSr);
    return ok != FALSE;
}

int apply_portable_profile_cli(const std::wstring& profile_path, bool silent) {
    std::string p_utf8 = wide_to_utf8(profile_path);
    PortableProfile prof;
    if (!load_portable_profile_file(p_utf8, prof)) {
        if (!silent) {
            MessageBoxW(nullptr, (L"Could not read portable profile:\n" + profile_path).c_str(),
                        L"Win32Bridge — Profile Deploy Error", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
    create_auto_safety_snapshot("Before-CLI-Profile-Deploy");
    save_config_file(get_config_path_utf8(), prof.config);
    apply_shell_tweaks_to_registry(prof.tweaks);
    if (!silent) {
        MessageBoxW(nullptr,
                    (L"Successfully deployed portable Win32Bridge profile:\n" + profile_path +
                     L"\n\nAn automatic rollback snapshot was saved before applying.").c_str(),
                    L"Win32Bridge — Profile Deployed", MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

int run_applet_rescue(HINSTANCE hInst, const std::wstring&, int initial_tab) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = rescue_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_RescueApplet";
    RegisterClassExW(&wc);

    RescueState st;
    st.hInst = hInst;
    st.init_tab = (initial_tab >= 0 && initial_tab <= 1) ? initial_tab : 0;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Windows Rescue, Cleaner & Snapshots",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 836, 574, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Windows Rescue, Cache Cleaner & Snapshots",
        L"Rebuild icons, clear stuck print jobs, clean shader cache, SFC/DISM & 1-click rollback",
        false);
    SendMessageW(hwnd, WM_RESCUE_APPLY_MODE, 0, 0);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
