#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <atomic>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum SearchCtrl {
    ID_SR_ROOT = 8401,
    ID_SR_QUERY = 8402,
    ID_SR_GO = 8403,
    ID_SR_STOP = 8404,
    ID_SR_LIST = 8405,
    ID_SR_STATUS = 8406,
};

constexpr UINT WM_SR_DONE = WM_APP + 71;

struct FoundFile {
    std::wstring name;
    std::wstring folder;
    std::wstring size_str;
};

struct SearchState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND edit_root = nullptr;
    HWND edit_query = nullptr;
    HWND lv = nullptr;
    HWND lbl_status = nullptr;

    std::atomic<bool> cancel{false};
    bool running = false;
    bool blocked_remote = false;
    std::wstring init_root;
    std::wstring init_query;

    std::wstring active_root;
    std::string active_needle_low;
    std::vector<FoundFile> results;
};

void walk_dir(SearchState* st, const std::wstring& dir, int depth) {
    if (st->cancel.load() || depth > 12 || st->results.size() >= 1000) return;

    std::wstring pattern = dir;
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    std::wstring base = pattern;
    pattern += L"*";

    WIN32_FIND_DATAW fd = {};
    HANDLE hf = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd,
                                 FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hf == INVALID_HANDLE_VALUE) return;

    std::vector<std::wstring> subdirs;
    do {
        if (st->cancel.load() || st->results.size() >= 1000) break;
        if (fd.cFileName[0] == L'.' &&
            (fd.cFileName[1] == L'\0' || (fd.cFileName[1] == L'.' && fd.cFileName[2] == L'\0'))) {
            continue;
        }
        bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        bool is_reparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

        std::string low_name = to_lower_ascii(wide_to_utf8(fd.cFileName));
        if (st->active_needle_low.empty() || low_name.find(st->active_needle_low) != std::string::npos) {
            FoundFile ff;
            ff.name = fd.cFileName;
            ff.folder = base;
            if (is_dir) {
                ff.size_str = L"<DIR>";
            } else {
                ULONGLONG sz = (static_cast<ULONGLONG>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
                ff.size_str = std::to_wstring((sz + 1023) / 1024) + L" KB";
            }
            st->results.push_back(std::move(ff));
        }

        if (is_dir && !is_reparse) {
            subdirs.push_back(base + fd.cFileName);
        }
    } while (FindNextFileW(hf, &fd));
    FindClose(hf);

    for (const auto& sd : subdirs) {
        if (st->cancel.load() || st->results.size() >= 1000) break;
        walk_dir(st, sd, depth + 1);
    }
}

DWORD WINAPI search_worker(LPVOID param) {
    auto* st = reinterpret_cast<SearchState*>(param);
    st->results.clear();
    walk_dir(st, st->active_root, 0);
    PostMessageW(st->hwnd, WM_SR_DONE, 0, 0);
    return 0;
}

void start_search(SearchState* st) {
    if (st->running) return;
    wchar_t rb[MAX_PATH] = {}, qb[256] = {};
    GetWindowTextW(st->edit_root, rb, MAX_PATH - 1);
    GetWindowTextW(st->edit_query, qb, 255);
    std::wstring root(rb);
    // Security guard: strictly disallow UNC/network roots
    if (root.rfind(L"\\\\", 0) == 0 || root.rfind(L"//", 0) == 0) {
        SetWindowTextW(st->lbl_status, L"Blocked remote UNC/SMB path for security. Use a local drive path.");
        return;
    }

    st->active_root = root;
    st->active_needle_low = to_lower_ascii(wide_to_utf8(qb));
    st->cancel.store(false);
    st->running = true;
    ListView_DeleteAllItems(st->lv);
    SetWindowTextW(st->lbl_status, L"Searching local files...");

    HANDLE th = CreateThread(nullptr, 0, search_worker, st, 0, nullptr);
    if (th) CloseHandle(th);
}

LRESULT CALLBACK search_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<SearchState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<SearchState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC", L"Local Folder:", WS_CHILD | WS_VISIBLE, 14, 14, 85, 22, hwnd, nullptr, st->hInst, nullptr);
            st->edit_root = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->init_root.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 102, 11, 230, 24,
                hwnd, reinterpret_cast<HMENU>(ID_SR_ROOT), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Name:", WS_CHILD | WS_VISIBLE, 344, 14, 48, 22, hwnd, nullptr, st->hInst, nullptr);
            st->edit_query = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->init_query.c_str(),
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 394, 11, 165, 24,
                hwnd, reinterpret_cast<HMENU>(ID_SR_QUERY), st->hInst, nullptr);

            CreateWindowExW(0, L"BUTTON", L"Search", WS_CHILD | WS_VISIBLE, 568, 10, 72, 26, hwnd, reinterpret_cast<HMENU>(ID_SR_GO), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Stop",   WS_CHILD | WS_VISIBLE, 646, 10, 62, 26, hwnd, reinterpret_cast<HMENU>(ID_SR_STOP), st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 46, 694, 370, hwnd, reinterpret_cast<HMENU>(ID_SR_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Filename", 230);
            lv_add_column(st->lv, 1, L"Folder", 355);
            lv_add_column(st->lv, 2, L"Size", 85);

            std::wstring init_msg = st->blocked_remote
                ? L"SECURITY: Blocked remote UNC/SMB search-ms: location parameter. Switched to local profile."
                : L"Double-click any result to open it. Remote UNC search-ms: vectors are strictly blocked.";
            st->lbl_status = CreateWindowExW(0, L"STATIC", init_msg.c_str(),
                WS_CHILD | WS_VISIBLE, 14, 424, 694, 22, hwnd, reinterpret_cast<HMENU>(ID_SR_STATUS), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            if (!st->init_query.empty()) start_search(st);
            return 0;
        }

        case WM_SR_DONE: {
            st->running = false;
            for (const auto& f : st->results) {
                lv_add_row(st->lv, {f.name, f.folder, f.size_str});
            }
            std::wstring msg = L"Found " + std::to_wstring(st->results.size()) + L" matching local item(s).";
            SetWindowTextW(st->lbl_status, msg.c_str());
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_SR_LIST && nm->code == NM_DBLCLK) {
                int sel = ListView_GetNextItem(st->lv, -1, LVNI_SELECTED);
                if (sel >= 0 && static_cast<size_t>(sel) < st->results.size()) {
                    const auto& f = st->results[static_cast<size_t>(sel)];
                    std::wstring full = f.folder + f.name;
                    ShellExecuteW(hwnd, L"open", full.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            return 0;
        }

        case WM_COMMAND:
            if (LOWORD(wp) == ID_SR_GO) start_search(st);
            else if (LOWORD(wp) == ID_SR_STOP) st->cancel.store(true);
            return 0;

        case WM_DESTROY:
            st->cancel.store(true);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_app_search(HINSTANCE hInst, const std::wstring& uri_str) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = search_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_SearchApp";
    RegisterClassExW(&wc);

    SearchState st;
    st.hInst = hInst;
    wchar_t prof[MAX_PATH] = L"C:\\";
    GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH);
    st.init_root = prof;

    ParsedUri u = parse_uri(wide_to_utf8(uri_str));
    if (u.valid && u.scheme == "search-ms") {
        SearchMsQuery sq = extract_search_ms_query(u);
        st.init_query = utf8_to_wide(sq.query);
        st.blocked_remote = sq.blocked_remote;
        if (!sq.local_location.empty()) st.init_root = utf8_to_wide(sq.local_location);
    }

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Safe Local File Search (search-ms:)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 738, 492, nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
