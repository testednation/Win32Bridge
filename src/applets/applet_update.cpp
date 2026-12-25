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
                14, 76, 675, 315, hwnd, reinterpret_cast<HMENU>(ID_LV_UPDATES), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Update Title", 390);
            lv_add_column(st->lv, 1, L"Size", 85);
            lv_add_column(st->lv, 2, L"Severity", 90);
            lv_add_column(st->lv, 3, L"Status", 95);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Click 'Check for Updates' or 'View Update History'.",
                WS_CHILD | WS_VISIBLE, 14, 400, 675, 22, hwnd, reinterpret_cast<HMENU>(ID_LBL_STATUS), st->hInst, nullptr);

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

        case WM_COMMAND:
            if (st->busy && LOWORD(wp) != ID_BTN_SERVICES) return 0;
            switch (LOWORD(wp)) {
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
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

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
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Windows Update (Classic WUA Client)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 718, 470, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Classic Windows Update (WUA)",
        L"Search, inspect history & install updates on your own schedule via native WUA COM",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
