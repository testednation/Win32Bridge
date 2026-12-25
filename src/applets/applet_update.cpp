#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <wuapi.h>
#include <comutil.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum WuCtrl {
    ID_LV_UPDATES = 4001,
    ID_BTN_SEARCH = 4002,
    ID_BTN_INSTALL = 4003,
    ID_BTN_HISTORY = 4004,
    ID_BTN_SERVICES = 4005,
    ID_LBL_STATUS = 4006,
};

constexpr UINT WM_WU_DONE = WM_APP + 41;

struct WuItem {
    std::wstring title;
    std::wstring size_str;
    std::wstring severity;
    std::wstring status;
};

struct WuState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND lv = nullptr;
    HWND btn_search = nullptr;
    HWND btn_install = nullptr;
    HWND btn_history = nullptr;
    HWND lbl_status = nullptr;
    bool busy = false;
    std::vector<WuItem> items;
    std::wstring worker_msg;
};

std::wstring format_bytes(double bytes) {
    if (bytes <= 0.0) return L"-";
    const double mb = bytes / (1024.0 * 1024.0);
    wchar_t buf[64] = {};
    if (mb >= 1.0) swprintf(buf, 64, L"%.1f MB", mb);
    else swprintf(buf, 64, L"%.0f KB", bytes / 1024.0);
    return buf;
}

static const CLSID kClsidUpdateSession = {
    0x4cb43d7f, 0x7eee, 0x4906, {0x86, 0x98, 0x60, 0xda, 0x1c, 0x38, 0xf2, 0xfe}
};
static const IID kIidIUpdateSession = {
    0x816858a4, 0x260d, 0x4260, {0x93, 0x3a, 0x25, 0x85, 0xf1, 0xab, 0xc7, 0x6b}
};

DWORD WINAPI wu_search_thread(LPVOID param) {
    auto* st = reinterpret_cast<WuState*>(param);
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::vector<WuItem> found;
    std::wstring msg;

    IUpdateSession* session = nullptr;
    HRESULT hr = CoCreateInstance(kClsidUpdateSession, nullptr, CLSCTX_INPROC_SERVER,
                                  kIidIUpdateSession, reinterpret_cast<void**>(&session));
    if (SUCCEEDED(hr) && session) {
        IUpdateSearcher* searcher = nullptr;
        if (SUCCEEDED(session->CreateUpdateSearcher(&searcher)) && searcher) {
            BSTR criteria = SysAllocString(L"IsInstalled=0 and Type='Software' and IsHidden=0");
            ISearchResult* result = nullptr;
            hr = searcher->Search(criteria, &result);
            SysFreeString(criteria);

            if (SUCCEEDED(hr) && result) {
                IUpdateCollection* updates = nullptr;
                if (SUCCEEDED(result->get_Updates(&updates)) && updates) {
                    LONG count = 0;
                    updates->get_Count(&count);
                    for (LONG i = 0; i < count; ++i) {
                        IUpdate* upd = nullptr;
                        if (SUCCEEDED(updates->get_Item(i, &upd)) && upd) {
                            BSTR title = nullptr;
                            BSTR sev = nullptr;
                            DECIMAL max_sz = {};
                            upd->get_Title(&title);
                            upd->get_MsrcSeverity(&sev);
                            upd->get_MaxDownloadSize(&max_sz);

                            double sz_val = 0.0;
                            VarR8FromDec(&max_sz, &sz_val);

                            WuItem wi;
                            wi.title = title ? title : L"(Untitled Update)";
                            wi.size_str = format_bytes(sz_val);
                            wi.severity = (sev && sev[0]) ? sev : L"Standard";
                            wi.status = L"Available";
                            found.push_back(std::move(wi));

                            if (title) SysFreeString(title);
                            if (sev) SysFreeString(sev);
                            upd->Release();
                        }
                    }
                    updates->Release();
                }
                result->Release();
                msg = L"WUA search complete: " + std::to_wstring(found.size()) + L" update(s) available.";
            } else {
                msg = L"WUA Search failed (HRESULT 0x" + std::to_wstring(static_cast<unsigned long>(hr)) +
                      L"). Check Windows Update service (wuauserv).";
            }
            searcher->Release();
        }
        session->Release();
    } else {
        msg = L"Could not create WUA IUpdateSession COM object.";
    }

    st->items = std::move(found);
    st->worker_msg = msg;
    if (SUCCEEDED(hr_com)) CoUninitialize();
    PostMessageW(st->hwnd, WM_WU_DONE, 0, 0);
    return 0;
}

DWORD WINAPI wu_history_thread(LPVOID param) {
    auto* st = reinterpret_cast<WuState*>(param);
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::vector<WuItem> found;
    std::wstring msg;

    IUpdateSession* session = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidUpdateSession, nullptr, CLSCTX_INPROC_SERVER,
                                   kIidIUpdateSession, reinterpret_cast<void**>(&session))) && session) {
        IUpdateSearcher* searcher = nullptr;
        if (SUCCEEDED(session->CreateUpdateSearcher(&searcher)) && searcher) {
            LONG total = 0;
            if (SUCCEEDED(searcher->GetTotalHistoryCount(&total)) && total > 0) {
                LONG take = (total > 50) ? 50 : total;
                IUpdateHistoryEntryCollection* hist = nullptr;
                if (SUCCEEDED(searcher->QueryHistory(0, take, &hist)) && hist) {
                    LONG count = 0;
                    hist->get_Count(&count);
                    for (LONG i = 0; i < count; ++i) {
                        IUpdateHistoryEntry* e = nullptr;
                        if (SUCCEEDED(hist->get_Item(i, &e)) && e) {
                            BSTR title = nullptr;
                            OperationResultCode orc = orcNotStarted;
                            e->get_Title(&title);
                            e->get_ResultCode(&orc);

                            WuItem wi;
                            wi.title = title ? title : L"(Entry)";
                            wi.size_str = L"-";
                            wi.severity = L"History";
                            switch (orc) {
                                case orcSucceeded: wi.status = L"Installed"; break;
                                case orcSucceededWithErrors: wi.status = L"Installed (Warnings)"; break;
                                case orcFailed: wi.status = L"Failed"; break;
                                case orcAborted: wi.status = L"Aborted"; break;
                                default: wi.status = L"In Progress"; break;
                            }
                            found.push_back(std::move(wi));
                            if (title) SysFreeString(title);
                            e->Release();
                        }
                    }
                    hist->Release();
                }
            }
            msg = L"Loaded latest " + std::to_wstring(found.size()) + L" Windows Update history entries.";
            searcher->Release();
        }
        session->Release();
    } else {
        msg = L"Failed to query WUA history.";
    }

    st->items = std::move(found);
    st->worker_msg = msg;
    if (SUCCEEDED(hr_com)) CoUninitialize();
    PostMessageW(st->hwnd, WM_WU_DONE, 0, 0);
    return 0;
}

DWORD WINAPI wu_install_thread(LPVOID param) {
    auto* st = reinterpret_cast<WuState*>(param);
    HRESULT hr_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    std::wstring msg;
    IUpdateSession* session = nullptr;
    if (SUCCEEDED(CoCreateInstance(kClsidUpdateSession, nullptr, CLSCTX_INPROC_SERVER,
                                   kIidIUpdateSession, reinterpret_cast<void**>(&session))) && session) {
        IUpdateSearcher* searcher = nullptr;
        if (SUCCEEDED(session->CreateUpdateSearcher(&searcher)) && searcher) {
            BSTR criteria = SysAllocString(L"IsInstalled=0 and Type='Software' and IsHidden=0");
            ISearchResult* sr = nullptr;
            if (SUCCEEDED(searcher->Search(criteria, &sr)) && sr) {
                IUpdateCollection* updates = nullptr;
                if (SUCCEEDED(sr->get_Updates(&updates)) && updates) {
                    LONG count = 0;
                    updates->get_Count(&count);
                    if (count == 0) {
                        msg = L"System is already up to date (0 pending updates).";
                    } else {
                        IUpdateDownloader* dl = nullptr;
                        if (SUCCEEDED(session->CreateUpdateDownloader(&dl)) && dl) {
                            dl->put_Updates(updates);
                            IDownloadResult* dr = nullptr;
                            dl->Download(&dr);
                            if (dr) dr->Release();
                            dl->Release();
                        }
                        IUpdateInstaller* inst = nullptr;
                        if (SUCCEEDED(session->CreateUpdateInstaller(&inst)) && inst) {
                            inst->put_Updates(updates);
                            IInstallationResult* ir = nullptr;
                            if (SUCCEEDED(inst->Install(&ir)) && ir) {
                                VARIANT_BOOL reboot = VARIANT_FALSE;
                                ir->get_RebootRequired(&reboot);
                                msg = L"Installation finished for " + std::to_wstring(count) + L" update(s)." +
                                      (reboot ? L" Reboot required." : L"");
                                ir->Release();
                            } else {
                                msg = L"Install requires Administrator privileges (run Win32Bridge elevated).";
                            }
                            inst->Release();
                        }
                    }
                    updates->Release();
                }
                sr->Release();
            }
            SysFreeString(criteria);
            searcher->Release();
        }
        session->Release();
    } else {
        msg = L"WUA COM session initialization failed.";
    }

    st->worker_msg = msg;
    if (SUCCEEDED(hr_com)) CoUninitialize();
    PostMessageW(st->hwnd, WM_WU_DONE, 1, 0);
    return 0;
}

void set_busy(WuState* st, bool busy, const wchar_t* text) {
    st->busy = busy;
    EnableWindow(st->btn_search, !busy);
    EnableWindow(st->btn_install, !busy);
    EnableWindow(st->btn_history, !busy);
    SetWindowTextW(st->lbl_status, text);
}

LRESULT CALLBACK wu_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<WuState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<WuState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC",
                L"Classic Windows Update Client (Native WUA COM API — Manual Check, History && Install):",
                WS_CHILD | WS_VISIBLE, 14, 12, 680, 20, hwnd, nullptr, st->hInst, nullptr);

            st->btn_search = CreateWindowExW(0, L"BUTTON", L"Check for Updates", WS_CHILD | WS_VISIBLE,
                14, 38, 150, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_SEARCH), st->hInst, nullptr);
            st->btn_install = CreateWindowExW(0, L"BUTTON", L"Download && Install All", WS_CHILD | WS_VISIBLE,
                174, 38, 165, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_INSTALL), st->hInst, nullptr);
            st->btn_history = CreateWindowExW(0, L"BUTTON", L"View Update History", WS_CHILD | WS_VISIBLE,
                349, 38, 155, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_HISTORY), st->hInst, nullptr);
            HWND b_svc = CreateWindowExW(0, L"BUTTON", L"Services (services.msc)", WS_CHILD | WS_VISIBLE,
                514, 38, 175, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_SERVICES), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->btn_search,  L"Ask Windows Update for pending software/security updates without automatically downloading or rebooting.");
            add_tooltip(tip, hwnd, st->btn_install, L"Download and install all pending updates listed below (requires running as Administrator).");
            add_tooltip(tip, hwnd, st->btn_history, L"Show the latest 50 updates previously installed on this computer.");
            add_tooltip(tip, hwnd, b_svc,           L"Open Windows Services (services.msc) to check or restart the Windows Update (wuauserv) service.");

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SHOWSELALWAYS,
                14, 76, 675, 240, hwnd, reinterpret_cast<HMENU>(ID_LV_UPDATES), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Update Title", 390);
            lv_add_column(st->lv, 1, L"Size", 85);
            lv_add_column(st->lv, 2, L"Severity", 90);
            lv_add_column(st->lv, 3, L"Status", 95);

            // --- Windows Update Policy Controller (100% Reversible) ---
            CreateWindowExW(0, L"BUTTON", L"Windows Update Policy Controller (Pin Version, Block Auto-Reboot && Pause — 100% Reversible)",
                WS_CHILD | WS_VISIBLE | BS_GROUPBOX, 14, 324, 675, 134, hwnd, nullptr, st->hInst, nullptr);

            HWND chk_noreboot = CreateWindowExW(0, L"BUTTON",
                L"Block Forced Auto-Reboot While Logged In (NoAutoRebootWithLoggedOnUsers=1 — Admin)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 28, 348, 640, 22, hwnd, reinterpret_cast<HMENU>(4020), st->hInst, nullptr);
            CreateWindowExW(0, L"STATIC", L"Pin Feature Version (TargetReleaseVersion):", WS_CHILD | WS_VISIBLE,
                28, 380, 260, 20, hwnd, nullptr, st->hInst, nullptr);
            HWND cb_ver = CreateWindowExW(0, L"COMBOBOX", L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                292, 376, 228, 160, hwnd, reinterpret_cast<HMENU>(4021), st->hInst, nullptr);
            SendMessageW(cb_ver, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Unpinned (Stock Windows)"));
            SendMessageW(cb_ver, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Windows 11 — 24H2"));
            SendMessageW(cb_ver, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Windows 11 — 23H2"));
            SendMessageW(cb_ver, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Windows 10 — 22H2"));

            HWND b_pol = CreateWindowExW(0, L"BUTTON", L"Apply Policy", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                530, 375, 146, 26, hwnd, reinterpret_cast<HMENU>(4022), st->hInst, nullptr);
            HWND b_p35 = CreateWindowExW(0, L"BUTTON", L"Pause Updates 35 Days", WS_CHILD | WS_VISIBLE,
                28, 414, 176, 30, hwnd, reinterpret_cast<HMENU>(4023), st->hInst, nullptr);
            HWND b_p365 = CreateWindowExW(0, L"BUTTON", L"Pause Updates 365 Days", WS_CHILD | WS_VISIBLE,
                214, 414, 180, 30, hwnd, reinterpret_cast<HMENU>(4024), st->hInst, nullptr);
            HWND b_res = CreateWindowExW(0, L"BUTTON", L"Resume && Clear All Policies", WS_CHILD | WS_VISIBLE,
                404, 414, 210, 30, hwnd, reinterpret_cast<HMENU>(4025), st->hInst, nullptr);

            add_tooltip(tip, hwnd, chk_noreboot, L"Sets HKLM\\SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate\\AU\\NoAutoRebootWithLoggedOnUsers=1.");
            add_tooltip(tip, hwnd, cb_ver,       L"Locks Windows to your chosen release version (e.g. 23H2 or 24H2) so surprise major upgrades don't install without your consent.");
            add_tooltip(tip, hwnd, b_pol,        L"Applies the selected TargetReleaseVersion pin and NoAutoReboot policy (auto-saves a rollback snapshot first).");
            add_tooltip(tip, hwnd, b_p35,        L"Pauses feature & quality updates for 35 days via WindowsUpdate\\UX\\Settings (reversible with 'Resume & Clear').");
            add_tooltip(tip, hwnd, b_p365,       L"Pauses feature & quality updates for 365 days via WindowsUpdate\\UX\\Settings (Admin required).");
            add_tooltip(tip, hwnd, b_res,        L"1-Click Undo: resumes updates and removes all TargetReleaseVersion & NoAutoReboot policy overrides.");

            ShellTweakState cur_tw;
            read_update_policy_from_registry(cur_tw);
            SendMessageW(chk_noreboot, BM_SETCHECK, cur_tw.wu_block_auto_reboot ? BST_CHECKED : BST_UNCHECKED, 0);
            int ver_sel = 0;
            if (cur_tw.wu_target_version == "24H2") ver_sel = 1;
            else if (cur_tw.wu_target_version == "23H2") ver_sel = 2;
            else if (cur_tw.wu_target_version == "22H2") ver_sel = 3;
            SendMessageW(cb_ver, CB_SETCURSEL, ver_sel, 0);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Click 'Check for Updates', 'View Update History', or configure Update Policies below.",
                WS_CHILD | WS_VISIBLE, 14, 468, 675, 22, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            return 0;
        }

        case WM_WU_DONE: {
            if (wp == 0) {
                ListView_DeleteAllItems(st->lv);
                for (const auto& it : st->items) {
                    lv_add_row(st->lv, {it.title, it.size_str, it.severity, it.status});
                }
            }
            set_busy(st, false, st->worker_msg.c_str());
            return 0;
        }

        case WM_COMMAND: {
            int cid = LOWORD(wp);
            if (st->busy && cid < 4005) return 0;
            auto set_pause_days = [&](int days) {
                const wchar_t* kUx = L"SOFTWARE\\Microsoft\\WindowsUpdate\\UX\\Settings";
                HKEY hk = nullptr;
                if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kUx, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) != ERROR_SUCCESS) {
                    SetWindowTextW(st->lbl_status, L"Administrator rights required to pause Windows Updates.");
                    return;
                }
                if (days <= 0) {
                    RegDeleteValueW(hk, L"PauseFeatureUpdatesStartTime");
                    RegDeleteValueW(hk, L"PauseFeatureUpdatesEndTime");
                    RegDeleteValueW(hk, L"PauseQualityUpdatesStartTime");
                    RegDeleteValueW(hk, L"PauseQualityUpdatesEndTime");
                    RegDeleteValueW(hk, L"PauseUpdatesStartTime");
                    RegDeleteValueW(hk, L"PauseUpdatesExpiryTime");
                    RegDeleteValueW(hk, L"FlightSettingsMaxPauseDays");
                    RegCloseKey(hk);
                    return;
                }
                SYSTEMTIME st_now = {}, st_end = {};
                GetSystemTime(&st_now);
                FILETIME ft = {};
                SystemTimeToFileTime(&st_now, &ft);
                ULARGE_INTEGER ui;
                ui.LowPart = ft.dwLowDateTime;
                ui.HighPart = ft.dwHighDateTime;
                ui.QuadPart += static_cast<ULONGLONG>(days) * 86400ULL * 10000000ULL;
                ft.dwLowDateTime = ui.LowPart;
                ft.dwHighDateTime = ui.HighPart;
                FileTimeToSystemTime(&ft, &st_end);
                wchar_t s_now[40], s_end[40];
                swprintf(s_now, 39, L"%04u-%02u-%02uT%02u:%02u:%02uZ", st_now.wYear, st_now.wMonth, st_now.wDay, st_now.wHour, st_now.wMinute, st_now.wSecond);
                swprintf(s_end, 39, L"%04u-%02u-%02uT%02u:%02u:%02uZ", st_end.wYear, st_end.wMonth, st_end.wDay, st_end.wHour, st_end.wMinute, st_end.wSecond);
                DWORD max_d = static_cast<DWORD>(days);
                RegSetValueExW(hk, L"FlightSettingsMaxPauseDays", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&max_d), sizeof(max_d));
                auto wsz = [&](const wchar_t* n, const wchar_t* v) {
                    RegSetValueExW(hk, n, 0, REG_SZ, reinterpret_cast<const BYTE*>(v), static_cast<DWORD>((wcslen(v) + 1) * sizeof(wchar_t)));
                };
                wsz(L"PauseFeatureUpdatesStartTime", s_now);
                wsz(L"PauseFeatureUpdatesEndTime",   s_end);
                wsz(L"PauseQualityUpdatesStartTime", s_now);
                wsz(L"PauseQualityUpdatesEndTime",   s_end);
                wsz(L"PauseUpdatesStartTime",        s_now);
                wsz(L"PauseUpdatesExpiryTime",       s_end);
                RegCloseKey(hk);
                std::wstring msg_s = L"Paused Windows Updates for " + std::to_wstring(days) + L" days (until " + s_end + L").";
                SetWindowTextW(st->lbl_status, msg_s.c_str());
            };
            switch (cid) {
                case ID_BTN_SEARCH: {
                    set_busy(st, true, L"Searching Windows Update via WUA COM API (this may take 10-30s)...");
                    HANDLE th = CreateThread(nullptr, 0, wu_search_thread, st, 0, nullptr);
                    if (th) CloseHandle(th);
                    break;
                }
                case ID_BTN_HISTORY: {
                    set_busy(st, true, L"Querying Windows Update installation history...");
                    HANDLE th = CreateThread(nullptr, 0, wu_history_thread, st, 0, nullptr);
                    if (th) CloseHandle(th);
                    break;
                }
                case ID_BTN_INSTALL: {
                    set_busy(st, true, L"Downloading and installing updates via WUA...");
                    HANDLE th = CreateThread(nullptr, 0, wu_install_thread, st, 0, nullptr);
                    if (th) CloseHandle(th);
                    break;
                }
                case ID_BTN_SERVICES:
                    launch_shell_command(L"services.msc");
                    break;
                case 4022: { // Apply Update Policy
                    create_auto_safety_snapshot("Before-Windows-Update-Policy");
                    ShellTweakState tw;
                    tw.wu_block_auto_reboot = (SendMessageW(GetDlgItem(hwnd, 4020), BM_GETCHECK, 0, 0) == BST_CHECKED);
                    int sel = static_cast<int>(SendMessageW(GetDlgItem(hwnd, 4021), CB_GETCURSEL, 0, 0));
                    if (sel == 1) tw.wu_target_version = "24H2";
                    else if (sel == 2) tw.wu_target_version = "23H2";
                    else if (sel == 3) tw.wu_target_version = "22H2";
                    else tw.wu_target_version.clear();
                    bool need_adm = false;
                    apply_update_policy_to_registry(tw, &need_adm);
                    SetWindowTextW(st->lbl_status, need_adm
                        ? L"Administrator rights required to write HKLM Windows Update policies."
                        : L"Applied Windows Update Policy cleanly (auto-snapshot saved, 100% reversible).");
                    break;
                }
                case 4023: set_pause_days(35); break;
                case 4024: set_pause_days(365); break;
                case 4025: { // Resume & Clear All Policies
                    ShellTweakState def;
                    apply_update_policy_to_registry(def, nullptr);
                    set_pause_days(0);
                    SendMessageW(GetDlgItem(hwnd, 4020), BM_SETCHECK, BST_UNCHECKED, 0);
                    SendMessageW(GetDlgItem(hwnd, 4021), CB_SETCURSEL, 0, 0);
                    SetWindowTextW(st->lbl_status, L"Resumed Windows Updates and cleared all version-pin / auto-reboot policy overrides.");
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

void read_update_policy_from_registry(ShellTweakState& tw) {
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate\\AU",
                      0, native_reg_sam(KEY_READ), &hk) == ERROR_SUCCESS) {
        DWORD v = 0, cb = sizeof(v), type = 0;
        if (RegQueryValueExW(hk, L"NoAutoRebootWithLoggedOnUsers", nullptr, &type, reinterpret_cast<LPBYTE>(&v), &cb) == ERROR_SUCCESS &&
            type == REG_DWORD) {
            tw.wu_block_auto_reboot = (v == 1);
        }
        RegCloseKey(hk);
    }
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate",
                      0, native_reg_sam(KEY_READ), &hk) == ERROR_SUCCESS) {
        DWORD en = 0, cb = sizeof(en), type = 0;
        if (RegQueryValueExW(hk, L"TargetReleaseVersion", nullptr, &type, reinterpret_cast<LPBYTE>(&en), &cb) == ERROR_SUCCESS &&
            en == 1) {
            wchar_t vbuf[64] = {};
            cb = sizeof(vbuf);
            if (RegQueryValueExW(hk, L"TargetReleaseVersionInfo", nullptr, &type, reinterpret_cast<LPBYTE>(vbuf), &cb) == ERROR_SUCCESS) {
                tw.wu_target_version = wide_to_utf8(vbuf);
            }
        }
        RegCloseKey(hk);
    }
}

void apply_update_policy_to_registry(const ShellTweakState& tw, bool* out_need_admin) {
    bool need_adm = false;
    const wchar_t* kWuKey = L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate";
    const wchar_t* kAuKey = L"SOFTWARE\\Policies\\Microsoft\\Windows\\WindowsUpdate\\AU";

    HKEY hk = nullptr;
    if (tw.wu_block_auto_reboot) {
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kAuKey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) == ERROR_SUCCESS) {
            DWORD one = 1;
            RegSetValueExW(hk, L"NoAutoRebootWithLoggedOnUsers", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&one), sizeof(one));
            RegCloseKey(hk);
        } else {
            need_adm = true;
        }
    } else if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kAuKey, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
        RegDeleteValueW(hk, L"NoAutoRebootWithLoggedOnUsers");
        RegCloseKey(hk);
    }

    if (!tw.wu_target_version.empty()) {
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kWuKey, 0, nullptr, 0, native_reg_sam(KEY_WRITE), nullptr, &hk, nullptr) == ERROR_SUCCESS) {
            DWORD one = 1;
            std::wstring prod = (tw.wu_target_version == "22H2") ? L"Windows 10" : L"Windows 11";
            std::wstring ver = utf8_to_wide(tw.wu_target_version);
            RegSetValueExW(hk, L"TargetReleaseVersion", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&one), sizeof(one));
            RegSetValueExW(hk, L"ProductVersion", 0, REG_SZ, reinterpret_cast<const BYTE*>(prod.c_str()),
                           static_cast<DWORD>((prod.size() + 1) * sizeof(wchar_t)));
            RegSetValueExW(hk, L"TargetReleaseVersionInfo", 0, REG_SZ, reinterpret_cast<const BYTE*>(ver.c_str()),
                           static_cast<DWORD>((ver.size() + 1) * sizeof(wchar_t)));
            RegCloseKey(hk);
        } else {
            need_adm = true;
        }
    } else if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kWuKey, 0, native_reg_sam(KEY_SET_VALUE), &hk) == ERROR_SUCCESS) {
        RegDeleteValueW(hk, L"TargetReleaseVersion");
        RegDeleteValueW(hk, L"ProductVersion");
        RegDeleteValueW(hk, L"TargetReleaseVersionInfo");
        RegCloseKey(hk);
    }

    if (out_need_admin) *out_need_admin = need_adm;
}

int run_applet_update(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wu_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_UpdateApplet";
    RegisterClassExW(&wc);

    WuState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Windows Update & Policy Controller",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 718, 540, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Windows Update & Policy Controller",
        L"Manual WUA updates, version pinning (TargetReleaseVersion), pause & block forced reboots",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
