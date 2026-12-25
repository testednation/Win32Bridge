#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <winioctl.h>
#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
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
    ID_SR_MFT = 8407,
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
    HWND chk_mft = nullptr;
    HWND lv = nullptr;
    HWND lbl_status = nullptr;

    std::atomic<bool> cancel{false};
    bool running = false;
    bool use_mft = false;
    bool mft_used_ok = false;
    bool blocked_remote = false;
    std::wstring init_root;
    std::wstring init_query;

    std::wstring active_root;
    std::string active_needle_low;
    std::vector<FoundFile> results;
};

bool try_ntfs_mft_scan(SearchState* st) {
    if (st->active_root.size() < 2 || st->active_root[1] != L':') return false;
    wchar_t drive = static_cast<wchar_t>(towupper(st->active_root[0]));
    std::wstring vol_path = L"\\\\.\\";
    vol_path.push_back(drive);
    vol_path.push_back(L':');

    HANDLE hvol = CreateFileW(vol_path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (hvol == INVALID_HANDLE_VALUE) return false;

    USN_JOURNAL_DATA ujd = {};
    DWORD br = 0;
    if (!DeviceIoControl(hvol, FSCTL_QUERY_USN_JOURNAL, nullptr, 0, &ujd, sizeof(ujd), &br, nullptr)) {
        CloseHandle(hvol);
        return false;
    }

    MFT_ENUM_DATA med = {};
    med.StartFileReferenceNumber = 0;
    med.LowUsn = 0;
    med.HighUsn = ujd.NextUsn;

    std::vector<BYTE> buf(64 * 1024);
    std::string root_low = to_lower_ascii(wide_to_utf8(st->active_root));
    std::wstring drive_prefix;
    drive_prefix.push_back(drive);
    drive_prefix += L":\\";

    while (!st->cancel.load() && st->results.size() < 1000) {
        DWORD out_bytes = 0;
        if (!DeviceIoControl(hvol, FSCTL_ENUM_USN_DATA, &med, sizeof(med),
                             buf.data(), static_cast<DWORD>(buf.size()), &out_bytes, nullptr)) {
            break;
        }
        if (out_bytes <= sizeof(USN)) break;

        DWORD offset = sizeof(USN);
        while (offset + sizeof(USN_RECORD) <= out_bytes && !st->cancel.load() && st->results.size() < 1000) {
            auto* rec = reinterpret_cast<const USN_RECORD*>(buf.data() + offset);
            if (rec->RecordLength == 0 || offset + rec->RecordLength > out_bytes) break;

            if (rec->FileNameLength > 0 && rec->FileNameOffset + rec->FileNameLength <= rec->RecordLength) {
                const wchar_t* fn_ptr = reinterpret_cast<const wchar_t*>(
                    reinterpret_cast<const BYTE*>(rec) + rec->FileNameOffset);
                std::wstring name(fn_ptr, rec->FileNameLength / sizeof(wchar_t));
                std::string low_name = to_lower_ascii(wide_to_utf8(name));
                if (st->active_needle_low.empty() || low_name.find(st->active_needle_low) != std::string::npos) {
                    FoundFile ff;
                    ff.name = name;
                    ff.folder = drive_prefix + L" [MFT FRN " + std::to_wstring(rec->FileReferenceNumber & 0x0000FFFFFFFFFFFFULL) + L"]";
                    ff.size_str = (rec->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? L"<DIR>" : L"(NTFS MFT)";
                    st->results.push_back(std::move(ff));
                }
            }
            offset += rec->RecordLength;
        }
        med.StartFileReferenceNumber = *reinterpret_cast<const DWORDLONG*>(buf.data());
    }

    CloseHandle(hvol);
    return true;
}

void walk_dir(SearchState* st, const std::wstring& dir, int depth) {
    if (st->cancel.load() || depth > 12 || st->results.size() >= 1000) return;

    std::wstring pattern = dir;
    if (!pattern.empty() && pattern.back() != L'\\') pattern.push_back(L'\\');
    std::wstring base = pattern;
    pattern += L"*";

    WIN32_FIND_DATAW fd = {};
    HANDLE hf = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd,
                                 FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hf == INVALID_HANDLE_VALUE) {
        // Fallback for Windows XP SP3 / Vista where FindExInfoBasic or LARGE_FETCH is unsupported
        hf = FindFirstFileExW(pattern.c_str(), FindExInfoStandard, &fd,
                              FindExSearchNameMatch, nullptr, 0);
    }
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
    st->mft_used_ok = false;
    if (st->use_mft) {
        st->mft_used_ok = try_ntfs_mft_scan(st);
    }
    if (!st->mft_used_ok) {
        walk_dir(st, st->active_root, 0);
    }
    PostMessageW(st->hwnd, WM_SR_DONE, 0, 0);
    return 0;
}

void start_search(SearchState* st) {
    if (st->running) return;
    wchar_t rb[MAX_PATH] = {}, qb[256] = {};
    GetWindowTextW(st->edit_root, rb, MAX_PATH - 1);
    GetWindowTextW(st->edit_query, qb, 255);
    std::wstring root(rb);
    if (root.rfind(L"\\\\", 0) == 0 || root.rfind(L"//", 0) == 0) {
        SetWindowTextW(st->lbl_status, L"Blocked remote UNC/SMB path for security. Use a local drive path.");
        return;
    }

    st->active_root = root;
    st->active_needle_low = to_lower_ascii(wide_to_utf8(qb));
    st->use_mft = (SendMessageW(st->chk_mft, BM_GETCHECK, 0, 0) == BST_CHECKED);
    st->cancel.store(false);
    st->running = true;
    ListView_DeleteAllItems(st->lv);
    SetWindowTextW(st->lbl_status, st->use_mft ? L"Scanning NTFS MFT / local files..." : L"Searching local files...");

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

            HWND b_go   = CreateWindowExW(0, L"BUTTON", L"Search", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 568, 10, 72, 26, hwnd, reinterpret_cast<HMENU>(ID_SR_GO), st->hInst, nullptr);
            HWND b_stop = CreateWindowExW(0, L"BUTTON", L"Stop",   WS_CHILD | WS_VISIBLE, 646, 10, 62, 26, hwnd, reinterpret_cast<HMENU>(ID_SR_STOP), st->hInst, nullptr);

            st->chk_mft = CreateWindowExW(0, L"BUTTON", L"Fast NTFS MFT Drive Scan (requires Administrator; falls back to folder scan automatically)",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 14, 40, 620, 22,
                hwnd, reinterpret_cast<HMENU>(ID_SR_MFT), st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 68, 694, 356, hwnd, reinterpret_cast<HMENU>(ID_SR_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Filename", 230);
            lv_add_column(st->lv, 1, L"Folder / Volume", 355);
            lv_add_column(st->lv, 2, L"Size", 85);

            std::wstring init_msg = st->blocked_remote
                ? L"SECURITY: Blocked remote UNC/SMB search-ms: location parameter. Switched to local profile."
                : L"Double-click any result to open it. Remote UNC search-ms: vectors are strictly blocked.";
            st->lbl_status = CreateWindowExW(0, L"STATIC", init_msg.c_str(),
                WS_CHILD | WS_VISIBLE, 14, 432, 694, 22, hwnd, reinterpret_cast<HMENU>(ID_SR_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->chk_mft, L"Reads the NTFS Master File Table USN journal directly for instant drive-wide filename lookup when running as Administrator.");
            add_tooltip(tip, hwnd, b_go,   L"Start searching local files safely (network UNC paths are blocked).");
            add_tooltip(tip, hwnd, b_stop, L"Cancel the active search immediately.");

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            if (!st->init_query.empty()) start_search(st);
            return 0;
        }

        case WM_SR_DONE: {
            st->running = false;
            for (const auto& f : st->results) {
                lv_add_row(st->lv, {f.name, f.folder, f.size_str});
            }
            std::wstring msg = L"Found " + std::to_wstring(st->results.size()) + L" matching local item(s)";
            if (st->mft_used_ok) msg += L" via Fast NTFS MFT Scan.";
            else if (st->use_mft) msg += L" (MFT scan needs Admin; used standard folder scan).";
            else msg += L".";
            SetWindowTextW(st->lbl_status, msg.c_str());
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_SR_LIST && nm->code == NM_DBLCLK) {
                int sel = ListView_GetNextItem(st->lv, -1, LVNI_SELECTED);
                if (sel >= 0 && static_cast<size_t>(sel) < st->results.size()) {
                    const auto& f = st->results[static_cast<size_t>(sel)];
                    if (f.folder.find(L"[MFT FRN") == std::wstring::npos) {
                        std::wstring full = f.folder + f.name;
                        ShellExecuteW(hwnd, L"open", full.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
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
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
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

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Safe Local File Search (NTFS MFT + Folder)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 738, 504, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Safe Local & NTFS MFT Search",
        L"Fast local filename search with remote SMB/UNC search-ms: phishing blocked",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
