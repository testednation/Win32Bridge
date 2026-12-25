#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <fstream>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum DefAppCtrl {
    ID_DA_LIST = 6301,
    ID_DA_SET_EXE = 6302,
    ID_DA_ADD_EXT = 6303,
    ID_DA_EDIT_EXT = 6304,
    ID_DA_CLASSIC = 6305,
    ID_DA_EXPORT = 6306,
    ID_DA_REFRESH = 6307,
    ID_DA_STATUS = 6308,
};

struct AssocItem {
    std::wstring target; // ".pdf" or "http"
    std::wstring category;
    std::wstring handler_name;
    std::wstring handler_exe;
};

struct DefAppState {
    HINSTANCE hInst = nullptr;
    HWND lv = nullptr;
    HWND edit_ext = nullptr;
    HWND lbl_status = nullptr;
    std::vector<std::pair<std::wstring, std::wstring>> targets = {
        {L".pdf",   L"Documents"},
        {L".txt",   L"Text"},
        {L".png",   L"Images"},
        {L".jpg",   L"Images"},
        {L".mp4",   L"Video"},
        {L".mp3",   L"Audio"},
        {L".wav",   L"Audio"},
        {L".zip",   L"Archives"},
        {L".html",  L"Web"},
        {L"http",   L"Web Protocol"},
        {L"https",  L"Web Protocol"},
        {L"mailto", L"Email Protocol"},
    };
    std::vector<AssocItem> rows;
};

std::wstring query_assoc_str(const std::wstring& target, ASSOCSTR what) {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD cch = MAX_PATH * 2;
    HRESULT hr = AssocQueryStringW(ASSOCF_NONE, what, target.c_str(), L"open", buf, &cch);
    if (SUCCEEDED(hr) && buf[0]) return buf;
    return L"(Unassigned)";
}

void refresh_assocs(DefAppState* st) {
    ListView_DeleteAllItems(st->lv);
    st->rows.clear();

    for (const auto& kv : st->targets) {
        AssocItem ai;
        ai.target = kv.first;
        ai.category = kv.second;
        ai.handler_name = query_assoc_str(kv.first, ASSOCSTR_FRIENDLYAPPNAME);
        ai.handler_exe  = query_assoc_str(kv.first, ASSOCSTR_EXECUTABLE);
        size_t idx = st->rows.size();
        st->rows.push_back(ai);
        lv_add_row(st->lv, {ai.target, ai.category, ai.handler_name, ai.handler_exe}, static_cast<LPARAM>(idx));
    }
    SetWindowTextW(st->lbl_status,
        (L"Loaded " + std::to_wstring(st->rows.size()) +
         L" file/protocol associations. Select any row and click 'Assign Win32 .exe...'.").c_str());
}

bool write_hkcu_sz(const std::wstring& subkey, const wchar_t* name, const std::wstring& val) {
    HKEY hk = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0,
                        KEY_WRITE, nullptr, &hk, nullptr) != ERROR_SUCCESS) return false;
    DWORD cb = static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t));
    bool ok = (RegSetValueExW(hk, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(val.c_str()), cb) == ERROR_SUCCESS);
    RegCloseKey(hk);
    return ok;
}

bool assign_exe_for_target(const std::wstring& target, const std::wstring& exe_path) {
    if (target.empty() || exe_path.empty()) return false;
    std::wstring cmd = L"\"" + exe_path + L"\" \"%1\"";
    if (target[0] == L'.') {
        std::wstring progid = L"Win32Bridge.Assoc" + target;
        if (!write_hkcu_sz(L"Software\\Classes\\" + progid + L"\\shell\\open\\command", nullptr, cmd)) return false;
        if (!write_hkcu_sz(L"Software\\Classes\\" + target, nullptr, progid)) return false;
    } else {
        std::wstring base = L"Software\\Classes\\" + target;
        write_hkcu_sz(base, L"URL Protocol", L"");
        if (!write_hkcu_sz(base + L"\\shell\\open\\command", nullptr, cmd)) return false;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return true;
}

LRESULT CALLBACK da_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DefAppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DefAppState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND hdr = CreateWindowExW(0, L"STATIC",
                L"Default File Types && Protocols (Pure Win32 — replaces ms-settings:defaultapps):",
                WS_CHILD | WS_VISIBLE, 14, 12, 620, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 36, 756, 300, hwnd, reinterpret_cast<HMENU>(ID_DA_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Type / Scheme", 100);
            lv_add_column(st->lv, 1, L"Category", 110);
            lv_add_column(st->lv, 2, L"Current App", 190);
            lv_add_column(st->lv, 3, L"Executable Path", 336);

            CreateWindowExW(0, L"STATIC", L"Inspect Extra Ext:", WS_CHILD | WS_VISIBLE, 14, 348, 108, 22, hwnd, nullptr, st->hInst, nullptr);
            st->edit_ext = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L".mkv",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 124, 345, 90, 24,
                hwnd, reinterpret_cast<HMENU>(ID_DA_EDIT_EXT), st->hInst, nullptr);
            HWND b_add = CreateWindowExW(0, L"BUTTON", L"Add to List", WS_CHILD | WS_VISIBLE,
                220, 344, 96, 26, hwnd, reinterpret_cast<HMENU>(ID_DA_ADD_EXT), st->hInst, nullptr);

            HWND b_set = CreateWindowExW(0, L"BUTTON", L"Assign Win32 .exe...", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                14, 382, 165, 30, hwnd, reinterpret_cast<HMENU>(ID_DA_SET_EXE), st->hInst, nullptr);
            HWND b_cpl = CreateWindowExW(0, L"BUTTON", L"Classic Default Programs", WS_CHILD | WS_VISIBLE,
                187, 382, 175, 30, hwnd, reinterpret_cast<HMENU>(ID_DA_CLASSIC), st->hInst, nullptr);
            HWND b_exp = CreateWindowExW(0, L"BUTTON", L"Export Report...", WS_CHILD | WS_VISIBLE,
                370, 382, 130, 30, hwnd, reinterpret_cast<HMENU>(ID_DA_EXPORT), st->hInst, nullptr);
            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh", WS_CHILD | WS_VISIBLE,
                508, 382, 92, 30, hwnd, reinterpret_cast<HMENU>(ID_DA_REFRESH), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 14, 420, 756, 22, hwnd, reinterpret_cast<HMENU>(ID_DA_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->edit_ext, L"Enter any file extension (like .mkv, .webp, .7z) or protocol scheme to inspect it.");
            add_tooltip(tip, hwnd, b_add, L"Add that extension or protocol to the table above.");
            add_tooltip(tip, hwnd, b_set, L"Pick any Win32 .exe file and bind it to the selected extension/protocol in HKCU\\Software\\Classes.");
            add_tooltip(tip, hwnd, b_cpl, L"Open the classic Windows Control Panel Default Programs interface.");
            add_tooltip(tip, hwnd, b_exp, L"Save a text backup of your current file & protocol associations.");
            add_tooltip(tip, hwnd, b_ref, L"Re-query all current Windows shell associations.");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(hdr, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            refresh_assocs(st);
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_DA_REFRESH:
                    refresh_assocs(st);
                    break;
                case ID_DA_ADD_EXT: {
                    wchar_t buf[64] = {};
                    GetWindowTextW(st->edit_ext, buf, 63);
                    std::wstring t(buf);
                    if (!t.empty()) {
                        st->targets.push_back({t, L"Custom"});
                        refresh_assocs(st);
                    }
                    break;
                }
                case ID_DA_SET_EXE: {
                    int sel = ListView_GetNextItem(st->lv, -1, LVNI_SELECTED);
                    if (sel < 0 || static_cast<size_t>(sel) >= st->rows.size()) break;
                    wchar_t file[MAX_PATH] = {};
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Executables (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
                    if (GetOpenFileNameW(&ofn)) {
                        const auto& target = st->rows[static_cast<size_t>(sel)].target;
                        if (assign_exe_for_target(target, file)) {
                            refresh_assocs(st);
                            SetWindowTextW(st->lbl_status,
                                (L"Assigned " + target + L" -> " + std::wstring(file) +
                                 L" (Note: Win10/11 UserChoice hashes may also require Classic Default Programs for http/pdf).").c_str());
                        }
                    }
                    break;
                }
                case ID_DA_CLASSIC:
                    launch_shell_command(L"control.exe /name Microsoft.DefaultPrograms");
                    break;
                case ID_DA_EXPORT: {
                    wchar_t file[MAX_PATH] = L"Win32Bridge-DefaultApps.txt";
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Text Report (*.txt)\0*.txt\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.lpstrDefExt = L"txt";
                    ofn.Flags = OFN_OVERWRITEPROMPT;
                    if (GetSaveFileNameW(&ofn)) {
                        std::ofstream ofs(wide_to_utf8(file), std::ios::binary | std::ios::trunc);
                        ofs << "# Win32Bridge Default Apps Snapshot\r\n";
                        for (const auto& r : st->rows) {
                            ofs << wide_to_utf8(r.target) << " | " << wide_to_utf8(r.handler_name)
                                << " | " << wide_to_utf8(r.handler_exe) << "\r\n";
                        }
                        SetWindowTextW(st->lbl_status, (L"Exported associations report to " + std::wstring(file)).c_str());
                    }
                    break;
                }
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_applet_default_apps(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = da_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_DefaultAppsApplet";
    RegisterClassExW(&wc);

    DefAppState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Default Apps & File Associations",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 800, 488, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Default Apps & File Associations",
        L"Inspect extensions & URL protocols via AssocQueryString and bind any Win32 .exe",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
