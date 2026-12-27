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
};

constexpr int kClW = 432;
constexpr int kClH = 476;
constexpr RECT kSearchBoxRect = {14, 48, kClW - 14, 80};
constexpr RECT kStatusRect = {16, 444, kClW - 16, 466};

struct ClipState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND prev_fg = nullptr;
    HWND edit_search = nullptr;
    HWND list = nullptr;
    bool dark = false;
    HBRUSH bg_brush = nullptr;
    HBRUSH input_brush = nullptr;
    std::wstring status_text;
    std::vector<ClipboardEntry> entries;
    std::vector<size_t> filtered_indices;

    ~ClipState() {
        if (bg_brush) DeleteObject(bg_brush);
        if (input_brush) DeleteObject(input_brush);
    }
};

std::wstring make_clean_preview(const std::wstring& s) {
    std::wstring out;
    out.reserve(std::min<size_t>(s.size(), 160));
    for (wchar_t c : s) {
        if (c == L'\r') continue;
        if (c == L'\n' || c == L'\t') out.push_back(L' ');
        else out.push_back(c);
        if (out.size() >= 140) {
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

void set_status(ClipState* st, const std::wstring& s) {
    st->status_text = s;
    if (st->hwnd) InvalidateRect(st->hwnd, &kStatusRect, FALSE);
}

void refresh_list(ClipState* st) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->filtered_indices.clear();

    wchar_t qbuf[128] = {};
    if (st->edit_search) GetWindowTextW(st->edit_search, qbuf, 127);
    std::string needle = to_lower_ascii(wide_to_utf8(qbuf));

    for (int pass = 0; pass < 2; ++pass) {
        bool want_pin = (pass == 0);
        for (size_t i = 0; i < st->entries.size(); ++i) {
            if (st->entries[i].pinned != want_pin) continue;
            if (!needle.empty()) {
                std::string hay = to_lower_ascii(wide_to_utf8(st->entries[i].text));
                if (hay.find(needle) == std::string::npos) continue;
            }
            st->filtered_indices.push_back(i);
            std::wstring prev = make_clean_preview(st->entries[i].text);
            SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(prev.c_str()));
        }
    }

    if (st->filtered_indices.empty()) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
        set_status(st, L"0 items shown \u2014 Copy text anywhere to build history");
    } else {
        SendMessageW(st->list, LB_SETCURSEL, 0, 0);
        set_status(st, std::to_wstring(st->filtered_indices.size()) +
                       L" item(s)  \u2022  Double-click or press Enter to paste");
    }
}

int selected_entry_index(ClipState* st) {
    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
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
        set_status(st, L"Copied selected snippet to clipboard.");
    }
}

void draw_search_glass(HDC dc, int cx, int cy, COLORREF col) {
    HPEN pen = CreatePen(PS_SOLID, 2, col);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - 5, cy - 5, cx + 4, cy + 4);
    MoveToEx(dc, cx + 2, cy + 2, nullptr);
    LineTo(dc, cx + 7, cy + 7);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pen);
}

LRESULT CALLBACK clip_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ClipState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<ClipState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);
            FluentPalette pal = get_fluent_palette(st->dark);
            st->bg_brush = CreateSolidBrush(pal.bg);
            st->input_brush = CreateSolidBrush(pal.input_bg);

            HWND b_clr = CreateWindowExW(0, L"BUTTON", L"Clear all",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kClW - 122, 11, 72, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_CLEAR), st->hInst, nullptr);
            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kClW - 44, 11, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_CL_CLOSE), st->hInst, nullptr);

            st->edit_search = CreateWindowExW(0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                40, 56, kClW - 64, 18, hwnd, reinterpret_cast<HMENU>(ID_CL_SEARCH), st->hInst, nullptr);
            SendMessageW(st->edit_search, WM_SETFONT, reinterpret_cast<WPARAM>(get_fluent_font(13, FW_NORMAL)), TRUE);
            SendMessageW(st->edit_search, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search clipboard history..."));

            st->list = CreateWindowExW(0, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                14, 88, kClW - 28, 304, hwnd, reinterpret_cast<HMENU>(ID_CL_LIST), st->hInst, nullptr);

            HWND b_paste = CreateWindowExW(0, L"BUTTON", L"Paste",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 14, 404, 102, 32, hwnd, reinterpret_cast<HMENU>(ID_CL_PASTE), st->hInst, nullptr);
            HWND b_copy  = CreateWindowExW(0, L"BUTTON", L"Copy",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 122, 404, 82, 32, hwnd, reinterpret_cast<HMENU>(ID_CL_COPY), st->hInst, nullptr);
            HWND b_pin   = CreateWindowExW(0, L"BUTTON", L"Pin / Unpin",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 210, 404, 116, 32, hwnd, reinterpret_cast<HMENU>(ID_CL_PIN), st->hInst, nullptr);
            HWND b_del   = CreateWindowExW(0, L"BUTTON", L"Delete",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 332, 404, 86, 32, hwnd, reinterpret_cast<HMENU>(ID_CL_DELETE), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->edit_search, L"Type any word to filter your saved clipboard history instantly.");
            add_tooltip(tip, hwnd, b_paste, L"Copy the selected item and paste it directly into the previous window.");
            add_tooltip(tip, hwnd, b_copy,  L"Place the selected item back on the Windows clipboard without closing.");
            add_tooltip(tip, hwnd, b_pin,   L"Pin important snippets so they stay at the top and survive Clear all.");
            add_tooltip(tip, hwnd, b_del,   L"Remove the selected snippet from history.");
            add_tooltip(tip, hwnd, b_clr,   L"Remove all unpinned snippets (pinned snippets stay safe).");
            add_tooltip(tip, hwnd, b_close, L"Close Clipboard History (Esc).");

            capture_current_clipboard_text(cfg.clipboard_max_items);
            st->entries = load_clipboard_history();
            refresh_list(st);
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlID == ID_CL_LIST) {
                mis->itemHeight = 60;
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            FluentPalette pal = get_fluent_palette(st->dark);

            if (dis->CtlID == ID_CL_LIST) {
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH bg = CreateSolidBrush(pal.bg);
                FillRect(dc, &r, bg);
                DeleteObject(bg);

                if (dis->itemID == static_cast<UINT>(-1)) return TRUE;
                RECT card = {r.left + 1, r.top + 3, r.right - 2, r.bottom - 3};

                if (st->filtered_indices.empty()) {
                    draw_fluent_card(dc, card, pal, 10, false);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, pal.text);
                    HGDIOBJ of = SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
                    RECT t1 = {card.left + 14, card.top + 9, card.right - 12, card.top + 28};
                    DrawTextW(dc, L"No clipboard items yet", -1, &t1, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SetTextColor(dc, pal.text_muted);
                    SelectObject(dc, get_fluent_font(11, FW_NORMAL));
                    RECT t2 = {card.left + 14, card.top + 29, card.right - 12, card.bottom - 6};
                    DrawTextW(dc, L"Copy text in any app \u2014 Win32Bridge saves snippets automatically",
                              -1, &t2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(dc, of);
                    return TRUE;
                }

                if (dis->itemID >= st->filtered_indices.size()) return TRUE;
                const auto& entry = st->entries[st->filtered_indices[dis->itemID]];
                bool selected = (dis->itemState & ODS_SELECTED) != 0;

                HBRUSH cbr = CreateSolidBrush(selected ? pal.card_hover : pal.card);
                HPEN cpen = CreatePen(PS_SOLID, 1, selected ? pal.accent : pal.border);
                HGDIOBJ ob = SelectObject(dc, cbr);
                HGDIOBJ op = SelectObject(dc, cpen);
                RoundRect(dc, card.left, card.top, card.right, card.bottom, 10, 10);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(cbr);
                DeleteObject(cpen);

                if (selected || entry.pinned) {
                    HBRUSH pbr = CreateSolidBrush(pal.accent);
                    HPEN ppen = CreatePen(PS_SOLID, 1, pal.accent);
                    HGDIOBJ ob2 = SelectObject(dc, pbr);
                    HGDIOBJ op2 = SelectObject(dc, ppen);
                    RoundRect(dc, card.left + 4, card.top + 10, card.left + 8, card.bottom - 10, 4, 4);
                    SelectObject(dc, ob2);
                    SelectObject(dc, op2);
                    DeleteObject(pbr);
                    DeleteObject(ppen);
                }

                SetBkMode(dc, TRANSPARENT);
                int right_pad = card.right - 12;

                // Size badge bottom-right + PINNED pill top-right
                std::wstring sz_txt = std::to_wstring(entry.text.size()) + L" ch";
                SetTextColor(dc, pal.text_muted);
                HGDIOBJ of = SelectObject(dc, get_fluent_font(10, FW_NORMAL));
                RECT szr = {card.right - 64, card.bottom - 20, card.right - 10, card.bottom - 4};
                DrawTextW(dc, sz_txt.c_str(), -1, &szr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                if (entry.pinned) {
                    RECT pinr = {card.right - 62, card.top + 7, card.right - 10, card.top + 23};
                    HBRUSH abr = CreateSolidBrush(pal.accent);
                    HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
                    HGDIOBJ ob3 = SelectObject(dc, abr);
                    HGDIOBJ op3 = SelectObject(dc, ap);
                    RoundRect(dc, pinr.left, pinr.top, pinr.right, pinr.bottom, 6, 6);
                    SelectObject(dc, ob3);
                    SelectObject(dc, op3);
                    DeleteObject(abr);
                    DeleteObject(ap);
                    SetTextColor(dc, pal.accent_text);
                    SelectObject(dc, get_fluent_font(10, FW_SEMIBOLD));
                    DrawTextW(dc, L"PINNED", -1, &pinr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    right_pad = card.right - 68;
                } else {
                    right_pad = card.right - 60;
                }

                std::wstring preview = make_clean_preview(entry.text);
                SetTextColor(dc, pal.text);
                SelectObject(dc, get_fluent_font(12, FW_NORMAL));
                RECT tr = {card.left + 15, card.top + 8, right_pad, card.bottom - 8};
                DrawTextW(dc, preview.c_str(), -1, &tr, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }

            if (dis->CtlID == ID_CL_PASTE) {
                draw_fluent_button(dis, FluentBtnStyle::Accent, st->dark);
                return TRUE;
            }
            if (dis->CtlID == ID_CL_CLOSE || dis->CtlID == ID_CL_CLEAR) {
                draw_fluent_button(dis, FluentBtnStyle::Subtle, st->dark);
                return TRUE;
            }
            draw_fluent_button(dis, FluentBtnStyle::Standard, st->dark);
            return TRUE;
        }

        case WM_CTLCOLORLISTBOX: {
            if (st && st->bg_brush) {
                HDC dc = reinterpret_cast<HDC>(wp);
                FluentPalette pal = get_fluent_palette(st->dark);
                SetBkColor(dc, pal.bg);
                return reinterpret_cast<LRESULT>(st->bg_brush);
            }
            break;
        }

        case WM_CTLCOLOREDIT: {
            if (st && st->input_brush) {
                HDC dc = reinterpret_cast<HDC>(wp);
                FluentPalette pal = get_fluent_palette(st->dark);
                SetTextColor(dc, pal.text);
                SetBkColor(dc, pal.input_bg);
                return reinterpret_cast<LRESULT>(st->input_brush);
            }
            break;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_PAINT: {
            PAINTSTRUCT ps = {};
            HDC dc = BeginPaint(hwnd, &ps);
            FluentPalette pal = get_fluent_palette(st ? st->dark : false);
            draw_fluent_flyout_bg(dc, hwnd, pal);

            // Header Cobalt Blue accent pill + title
            HBRUSH abr = CreateSolidBrush(pal.accent);
            HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
            HGDIOBJ ob = SelectObject(dc, abr);
            HGDIOBJ op = SelectObject(dc, ap);
            RoundRect(dc, 16, 17, 21, 33, 4, 4);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(abr);
            DeleteObject(ap);

            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, pal.text);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(16, FW_SEMIBOLD));
            RECT htr = {28, 12, kClW - 130, 38};
            DrawTextW(dc, L"Clipboard", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            // Rounded Fluent Search Box container with Cobalt Blue bottom accent line
            draw_fluent_card(dc, kSearchBoxRect, pal, 8, false);
            HPEN bpen = CreatePen(PS_SOLID, 2, pal.accent);
            HGDIOBJ obp = SelectObject(dc, bpen);
            MoveToEx(dc, kSearchBoxRect.left + 6, kSearchBoxRect.bottom - 1, nullptr);
            LineTo(dc, kSearchBoxRect.right - 6, kSearchBoxRect.bottom - 1);
            SelectObject(dc, obp);
            DeleteObject(bpen);
            draw_search_glass(dc, kSearchBoxRect.left + 14, (kSearchBoxRect.top + kSearchBoxRect.bottom) / 2, pal.text_muted);

            // Subtle divider above footer buttons
            HPEN dpen = CreatePen(PS_SOLID, 1, pal.border);
            HGDIOBJ odp = SelectObject(dc, dpen);
            MoveToEx(dc, 14, 397, nullptr);
            LineTo(dc, kClW - 14, 397);
            SelectObject(dc, odp);
            DeleteObject(dpen);

            // Status caption
            SetTextColor(dc, pal.text_muted);
            SelectObject(dc, get_fluent_font(11, FW_NORMAL));
            DrawTextW(dc, st->status_text.c_str(), -1, const_cast<RECT*>(&kStatusRect),
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, of);

            EndPaint(hwnd, &ps);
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
            if (id == ID_CL_LIST && HIWORD(wp) == LBN_DBLCLK) {
                paste_selected(st, hwnd, true);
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
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_ClipboardFlyout";
    RegisterClassExW(&wc);

    ClipState st;
    st.hInst = hInst;
    st.prev_fg = prev_fg;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Win32Bridge — Clipboard History",
        WS_POPUP,
        0, 0, kClW, kClH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    position_bottom_right_flyout(hwnd, kClW, kClH);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
