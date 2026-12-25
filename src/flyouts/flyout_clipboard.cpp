#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum ClipCtrl {
    ID_CL_SEARCH = 7401,
    ID_CL_LIST = 7402,
    ID_CL_PASTE = 7403,
    ID_CL_COPY = 7404,
    ID_CL_PIN = 7405,
    ID_CL_DELETE = 7406,
    ID_CL_CLEAR = 7407,
    ID_CL_CLOSE = 7408,
    ID_CL_STATUS = 7409,
};

struct ClipState {
    HINSTANCE hInst = nullptr;
    HWND prev_fg = nullptr;
    HWND edit_search = nullptr;
    HWND lv = nullptr;
    HWND lbl_status = nullptr;
    std::vector<ClipboardEntry> entries;
    std::vector<size_t> filtered_indices;
};

std::wstring make_single_line_preview(const std::wstring& s) {
    std::wstring out;
    out.reserve(std::min<size_t>(s.size(), 120));
    for (wchar_t c : s) {
        if (c == L'\r') continue;
        if (c == L'\n' || c == L'\t') out.push_back(L' ');
        else out.push_back(c);
        if (out.size() >= 110) {
            out += L"...";
            break;
        }
    }
    return out;
}

void capture_current_clipboard_text(int max_items) {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return;
    if (!OpenClipboard(nullptr)) return;
    HANDLE hdata = GetClipboardData(CF_UNICODETEXT);
    if (hdata) {
        const wchar_t* ptr = static_cast<const wchar_t*>(GlobalLock(hdata));
        if (ptr && ptr[0]) {
            std::wstring text(ptr);
            GlobalUnlock(hdata);
            CloseClipboard();
            append_clipboard_history(text, max_items);
            return;
        }
        if (ptr) GlobalUnlock(hdata);
    }
    CloseClipboard();
}

void refresh_list(ClipState* st) {
    ListView_DeleteAllItems(st->lv);
    st->filtered_indices.clear();

    wchar_t qbuf[128] = {};
    if (st->edit_search) GetWindowTextW(st->edit_search, qbuf, 127);
    std::string needle = to_lower_ascii(wide_to_utf8(qbuf));

    // Show pinned items first, then recent items
    for (int pass = 0; pass < 2; ++pass) {
        bool want_pin = (pass == 0);
        for (size_t i = 0; i < st->entries.size(); ++i) {
            if (st->entries[i].pinned != want_pin) continue;
            if (!needle.empty()) {
                std::string hay = to_lower_ascii(wide_to_utf8(st->entries[i].text));
                if (hay.find(needle) == std::string::npos) continue;
            }
            st->filtered_indices.push_back(i);
            lv_add_row(st->lv, {
                st->entries[i].pinned ? L"[PIN]" : L"",
                make_single_line_preview(st->entries[i].text),
                std::to_wstring(st->entries[i].text.size()) + L" ch"
            }, static_cast<LPARAM>(i));
        }
    }

    if (ListView_GetItemCount(st->lv) > 0) {
        ListView_SetItemState(st->lv, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    std::wstring msg = std::to_wstring(st->filtered_indices.size()) + L" item(s) shown — Double-click or press Paste to insert.";
    SetWindowTextW(st->lbl_status, msg.c_str());
}

int selected_entry_index(ClipState* st) {
    int sel = ListView_GetNextItem(st->lv, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->filtered_indices.size()) return -1;
    return static_cast<int>(st->filtered_indices[static_cast<size_t>(sel)]);
}

void paste_selected(ClipState* st, HWND hwnd, bool send_ctrl_v) {
    int idx = selected_entry_index(st);
    if (idx < 0 || static_cast<size_t>(idx) >= st->entries.size()) return;
    std::wstring text = st->entries[static_cast<size_t>(idx)].text;
    copy_text_to_clipboard(hwnd, text);

    if (send_ctrl_v) {
        ShowWindow(hwnd, SW_HIDE);
        if (st->prev_fg && IsWindow(st->prev_fg)) {
            SetForegroundWindow(st->prev_fg);
            Sleep(60);
            INPUT inputs[4] = {};
            inputs[0].type = INPUT_KEYBOARD; inputs[0].ki.wVk = VK_CONTROL;
            inputs[1].type = INPUT_KEYBOARD; inputs[1].ki.wVk = 'V';
            inputs[2].type = INPUT_KEYBOARD; inputs[2].ki.wVk = 'V'; inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
            inputs[3].type = INPUT_KEYBOARD; inputs[3].ki.wVk = VK_CONTROL; inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(4, inputs, sizeof(INPUT));
        }
        DestroyWindow(hwnd);
    } else {
        SetWindowTextW(st->lbl_status, L"Copied selected entry to clipboard.");
    }
}

LRESULT CALLBACK clip_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ClipState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<ClipState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND title = CreateWindowExW(0, L"STATIC", L"Double-click or press Enter to paste (Esc closes):",
                WS_CHILD | WS_VISIBLE, 12, 10, 360, 20, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                404, 6, 26, 22, hwnd, reinterpret_cast<HMENU>(ID_CL_CLOSE), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Filter:", WS_CHILD | WS_VISIBLE, 12, 38, 42, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_search = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 56, 35, 374, 24,
                hwnd, reinterpret_cast<HMENU>(ID_CL_SEARCH), st->hInst, nullptr);

            st->lv = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                12, 66, 418, 248, hwnd, reinterpret_cast<HMENU>(ID_CL_LIST), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv, 0, L"Pin", 46);
            lv_add_column(st->lv, 1, L"Clipboard Text", 296);
            lv_add_column(st->lv, 2, L"Size", 54);

            HWND b_paste = CreateWindowExW(0, L"BUTTON", L"Paste",          WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 12, 322, 74, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_PASTE), st->hInst, nullptr);
            HWND b_copy  = CreateWindowExW(0, L"BUTTON", L"Copy",           WS_CHILD | WS_VISIBLE, 92, 322, 64, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_COPY), st->hInst, nullptr);
            HWND b_pin   = CreateWindowExW(0, L"BUTTON", L"Pin / Unpin",    WS_CHILD | WS_VISIBLE, 162, 322, 86, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_PIN), st->hInst, nullptr);
            HWND b_del   = CreateWindowExW(0, L"BUTTON", L"Delete",         WS_CHILD | WS_VISIBLE, 254, 322, 64, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_DELETE), st->hInst, nullptr);
            HWND b_clr   = CreateWindowExW(0, L"BUTTON", L"Clear Unpinned", WS_CHILD | WS_VISIBLE, 324, 322, 106, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_CLEAR), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready.",
                WS_CHILD | WS_VISIBLE, 12, 356, 418, 20, hwnd, reinterpret_cast<HMENU>(ID_CL_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->edit_search, L"Type any word to filter your saved clipboard history instantly.");
            add_tooltip(tip, hwnd, b_paste, L"Copy the selected item and paste it directly into the window you were just using.");
            add_tooltip(tip, hwnd, b_copy,  L"Place the selected item back on the Windows clipboard without closing this popup.");
            add_tooltip(tip, hwnd, b_pin,   L"Pin important snippets so they stay at the top and survive Clear Unpinned.");
            add_tooltip(tip, hwnd, b_del,   L"Remove the selected snippet from history.");
            add_tooltip(tip, hwnd, b_clr,   L"Remove all non-pinned snippets (pinned items stay safe).");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);

            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            capture_current_clipboard_text(cfg.clipboard_max_items);
            st->entries = load_clipboard_history();
            refresh_list(st);
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_CL_LIST && nm->code == NM_DBLCLK) {
                paste_selected(st, hwnd, true);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == VK_RETURN) paste_selected(st, hwnd, true);
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_CL_SEARCH && HIWORD(wp) == EN_CHANGE) {
                refresh_list(st);
                return 0;
            }
            switch (id) {
                case ID_CL_CLOSE: DestroyWindow(hwnd); break;
                case ID_CL_PASTE: paste_selected(st, hwnd, true); break;
                case ID_CL_COPY:  paste_selected(st, hwnd, false); break;
                case ID_CL_PIN: {
                    int idx = selected_entry_index(st);
                    if (idx >= 0 && static_cast<size_t>(idx) < st->entries.size()) {
                        st->entries[static_cast<size_t>(idx)].pinned = !st->entries[static_cast<size_t>(idx)].pinned;
                        save_clipboard_history(st->entries);
                        refresh_list(st);
                    }
                    break;
                }
                case ID_CL_DELETE: {
                    int idx = selected_entry_index(st);
                    if (idx >= 0 && static_cast<size_t>(idx) < st->entries.size()) {
                        st->entries.erase(st->entries.begin() + idx);
                        save_clipboard_history(st->entries);
                        refresh_list(st);
                    }
                    break;
                }
                case ID_CL_CLEAR: {
                    st->entries.erase(
                        std::remove_if(st->entries.begin(), st->entries.end(),
                                       [](const ClipboardEntry& e) { return !e.pinned; }),
                        st->entries.end());
                    save_clipboard_history(st->entries);
                    refresh_list(st);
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

int run_flyout_clipboard(HINSTANCE hInst, const std::wstring&) {
    HWND prev_fg = GetForegroundWindow();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = clip_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_ClipboardFlyout";
    RegisterClassExW(&wc);

    ClipState st;
    st.hInst = hInst;
    st.prev_fg = prev_fg;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Win32Bridge — Clipboard History",
        WS_POPUP | WS_BORDER,
        0, 0, 444, 386, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst, L"Clipboard History (Ctrl+Alt+V)", L"", true);
    position_bottom_right_flyout(hwnd, 444, 386 + kCompactHeaderH);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
