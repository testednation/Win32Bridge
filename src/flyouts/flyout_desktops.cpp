#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Minimal IVirtualDesktopManager COM definition (Win10/11; safely skipped on XP/7/8)
struct W32B_IVirtualDesktopManager : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsWindowOnCurrentVirtualDesktop(HWND topLevelWindow, BOOL* onCurrentDesktop) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetWindowDesktopId(HWND topLevelWindow, GUID* desktopId) = 0;
    virtual HRESULT STDMETHODCALLTYPE MoveWindowToDesktop(HWND topLevelWindow, REFGUID desktopId) = 0;
};

static const CLSID kClsidVirtualDesktopManager = {
    0xaa509086, 0x5ca9, 0x4c25, {0x8f, 0x95, 0x58, 0x9d, 0x3c, 0x07, 0xb4, 0x8a}
};
static const IID kIidVirtualDesktopManager = {
    0xa5cd92ff, 0x29be, 0x454c, {0x8d, 0x04, 0xd8, 0x28, 0x79, 0xfb, 0x3f, 0x1b}
};

enum DeskCtrl {
    ID_DK_FILTER = 7501,
    ID_DK_LIST = 7502,
    ID_DK_SWITCH = 7503,
    ID_DK_MINIMIZE = 7504,
    ID_DK_CLOSEWIN = 7505,
    ID_DK_REFRESH = 7506,
    ID_DK_PREV = 7507,
    ID_DK_NEXT = 7508,
    ID_DK_NEW = 7509,
    ID_DK_CLOSE = 7511,
};

constexpr int kDkW = 648;
constexpr int kDkH = 466;
constexpr RECT kDkSearchRect = {14, 90, kDkW - 14, 122};
constexpr RECT kDkStatusRect = {376, 404, kDkW - 16, 434};

struct WinEntry {
    HWND hwnd = nullptr;
    std::wstring title;
    std::wstring exe_name;
    std::wstring desktop_state;
};

struct DeskState {
    HINSTANCE hInst = nullptr;
    HWND self_hwnd = nullptr;
    HWND edit_filter = nullptr;
    HWND list = nullptr;
    bool dark = false;
    HBRUSH bg_brush = nullptr;
    HBRUSH input_brush = nullptr;
    std::wstring status_text;
    W32B_IVirtualDesktopManager* vdm = nullptr;
    std::vector<WinEntry> all_wins;
    std::vector<size_t> filtered;

    ~DeskState() {
        if (vdm) vdm->Release();
        if (bg_brush) DeleteObject(bg_brush);
        if (input_brush) DeleteObject(input_brush);
    }
};

std::wstring get_exe_for_hwnd(HWND h) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == 0) return L"";
    using QueryFullNameFn = BOOL(WINAPI*)(HANDLE, DWORD, LPWSTR, PDWORD);
    static QueryFullNameFn pQueryFull = reinterpret_cast<QueryFullNameFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryFullProcessImageNameW"));
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) hp = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) return L"PID " + std::to_wstring(pid);
    wchar_t path[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring out = L"PID " + std::to_wstring(pid);
    if (pQueryFull && pQueryFull(hp, 0, path, &sz)) {
        std::wstring full(path, sz);
        size_t pos = full.find_last_of(L"\\/");
        out = (pos != std::wstring::npos) ? full.substr(pos + 1) : full;
    }
    CloseHandle(hp);
    return out;
}

BOOL CALLBACK enum_top_windows(HWND h, LPARAM lp) {
    auto* st = reinterpret_cast<DeskState*>(lp);
    if (h == st->self_hwnd) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
    if ((ex & WS_EX_TOOLWINDOW) != 0) return TRUE;

    int len = GetWindowTextLengthW(h);
    if (len <= 0) return TRUE;
    std::wstring title(static_cast<size_t>(len) + 1, L'\0');
    GetWindowTextW(h, &title[0], len + 1);
    while (!title.empty() && title.back() == L'\0') title.pop_back();
    if (title.empty() || title == L"Program Manager") return TRUE;

    WinEntry we;
    we.hwnd = h;
    we.title = title;
    we.exe_name = get_exe_for_hwnd(h);
    we.desktop_state = IsIconic(h) ? L"Minimized" : L"Current Desktop";

    if (st->vdm) {
        BOOL on_cur = TRUE;
        if (SUCCEEDED(st->vdm->IsWindowOnCurrentVirtualDesktop(h, &on_cur))) {
            if (!on_cur) we.desktop_state = L"Other Desktop";
            else if (IsIconic(h)) we.desktop_state = L"Current (Min)";
        }
    }

    st->all_wins.push_back(std::move(we));
    return TRUE;
}

void rebuild_filtered_list(DeskState* st) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->filtered.clear();

    wchar_t qbuf[128] = {};
    if (st->edit_filter) GetWindowTextW(st->edit_filter, qbuf, 127);
    std::string needle = to_lower_ascii(wide_to_utf8(qbuf));

    for (size_t i = 0; i < st->all_wins.size(); ++i) {
        const auto& w = st->all_wins[i];
        if (!needle.empty()) {
            std::string hay = to_lower_ascii(wide_to_utf8(w.title) + " " + wide_to_utf8(w.exe_name));
            if (hay.find(needle) == std::string::npos) continue;
        }
        st->filtered.push_back(i);
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(w.title.c_str()));
    }

    if (st->filtered.empty()) {
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
    } else {
        SendMessageW(st->list, LB_SETCURSEL, 0, 0);
    }

    st->status_text = std::to_wstring(st->filtered.size()) + L" window(s)" +
                      (st->vdm ? L"  \u2022  Virtual Desktop API active" : L"  \u2022  Enter to switch");
    if (st->self_hwnd) InvalidateRect(st->self_hwnd, &kDkStatusRect, FALSE);
}

void reload_windows(DeskState* st) {
    st->all_wins.clear();
    EnumWindows(enum_top_windows, reinterpret_cast<LPARAM>(st));
    rebuild_filtered_list(st);
}

void send_win_ctrl_key(WORD vk) {
    INPUT inputs[6] = {};
    inputs[0].type = INPUT_KEYBOARD; inputs[0].ki.wVk = VK_LWIN;
    inputs[1].type = INPUT_KEYBOARD; inputs[1].ki.wVk = VK_CONTROL;
    inputs[2].type = INPUT_KEYBOARD; inputs[2].ki.wVk = vk;
    inputs[3].type = INPUT_KEYBOARD; inputs[3].ki.wVk = vk; inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[4].type = INPUT_KEYBOARD; inputs[4].ki.wVk = VK_CONTROL; inputs[4].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[5].type = INPUT_KEYBOARD; inputs[5].ki.wVk = VK_LWIN; inputs[5].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(6, inputs, sizeof(INPUT));
}

HWND selected_target_hwnd(DeskState* st) {
    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || static_cast<size_t>(sel) >= st->filtered.size()) return nullptr;
    return st->all_wins[st->filtered[static_cast<size_t>(sel)]].hwnd;
}

void switch_to_selected(DeskState* st, HWND self_hwnd) {
    HWND target = selected_target_hwnd(st);
    if (!target || !IsWindow(target)) return;
    if (IsIconic(target)) ShowWindow(target, SW_RESTORE);
    SetForegroundWindow(target);
    DestroyWindow(self_hwnd);
}

void draw_dk_search_glass(HDC dc, int cx, int cy, COLORREF col) {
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

LRESULT CALLBACK desk_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DeskState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DeskState*>(cs->lpCreateParams);
            st->self_hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);
            FluentPalette pal = get_fluent_palette(st->dark);
            st->bg_brush = CreateSolidBrush(pal.bg);
            st->input_brush = CreateSolidBrush(pal.input_bg);

            CoCreateInstance(kClsidVirtualDesktopManager, nullptr, CLSCTX_INPROC_SERVER,
                             kIidVirtualDesktopManager, reinterpret_cast<void**>(&st->vdm));

            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kDkW - 44, 11, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_DK_CLOSE), st->hInst, nullptr);

            // Virtual Desktop toolbar pills
            HWND b_prev = CreateWindowExW(0, L"BUTTON", L"\u2039  Prev Desktop",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 14, 48, 134, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_PREV), st->hInst, nullptr);
            HWND b_next = CreateWindowExW(0, L"BUTTON", L"Next Desktop  \u203A",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 156, 48, 134, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_NEXT), st->hInst, nullptr);
            HWND b_new = CreateWindowExW(0, L"BUTTON", L"+ New Desktop",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 298, 48, 132, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_NEW), st->hInst, nullptr);
            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, kDkW - 96, 48, 82, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_REFRESH), st->hInst, nullptr);

            st->edit_filter = CreateWindowExW(0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                40, 98, kDkW - 64, 18, hwnd, reinterpret_cast<HMENU>(ID_DK_FILTER), st->hInst, nullptr);
            SendMessageW(st->edit_filter, WM_SETFONT, reinterpret_cast<WPARAM>(get_fluent_font(13, FW_NORMAL)), TRUE);
            SendMessageW(st->edit_filter, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Filter open windows by title or process name..."));

            st->list = CreateWindowExW(0, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
                14, 130, kDkW - 28, 256, hwnd, reinterpret_cast<HMENU>(ID_DK_LIST), st->hInst, nullptr);

            HWND b_sw  = CreateWindowExW(0, L"BUTTON", L"Switch To",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 14, 404, 114, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_SWITCH), st->hInst, nullptr);
            HWND b_min = CreateWindowExW(0, L"BUTTON", L"Minimize",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 136, 404, 100, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_MINIMIZE), st->hInst, nullptr);
            HWND b_cls = CreateWindowExW(0, L"BUTTON", L"Close Window",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 244, 404, 120, 32, hwnd, reinterpret_cast<HMENU>(ID_DK_CLOSEWIN), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_close, L"Close Task View & Window Switcher (Esc).");
            add_tooltip(tip, hwnd, st->edit_filter, L"Type part of a window title or program name to jump straight to it.");
            add_tooltip(tip, hwnd, b_sw,   L"Bring the selected window to the front (restoring it if minimized).");
            add_tooltip(tip, hwnd, b_min,  L"Minimize the selected window to the taskbar.");
            add_tooltip(tip, hwnd, b_cls,  L"Send a polite Close (WM_CLOSE) request to the selected window.");
            add_tooltip(tip, hwnd, b_ref,  L"Re-scan all currently open desktop windows.");
            add_tooltip(tip, hwnd, b_prev, L"Switch to the previous Windows Virtual Desktop (Win+Ctrl+Left).");
            add_tooltip(tip, hwnd, b_next, L"Switch to the next Windows Virtual Desktop (Win+Ctrl+Right).");
            add_tooltip(tip, hwnd, b_new,  L"Create a fresh Virtual Desktop (Win+Ctrl+D).");

            reload_windows(st);
            SetFocus(st->edit_filter);
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mis->CtlID == ID_DK_LIST) {
                mis->itemHeight = 48;
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            FluentPalette pal = get_fluent_palette(st->dark);

            if (dis->CtlID == ID_DK_LIST) {
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH bg = CreateSolidBrush(pal.bg);
                FillRect(dc, &r, bg);
                DeleteObject(bg);

                if (dis->itemID == static_cast<UINT>(-1)) return TRUE;
                RECT card = {r.left + 1, r.top + 3, r.right - 2, r.bottom - 3};

                if (st->filtered.empty()) {
                    draw_fluent_card(dc, card, pal, 10, false);
                    SetBkMode(dc, TRANSPARENT);
                    SetTextColor(dc, pal.text_muted);
                    HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_NORMAL));
                    RECT tr = {card.left + 14, card.top, card.right - 14, card.bottom};
                    DrawTextW(dc, L"No open desktop windows match this filter.", -1, &tr,
                              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    SelectObject(dc, of);
                    return TRUE;
                }

                if (dis->itemID >= st->filtered.size()) return TRUE;
                const auto& we = st->all_wins[st->filtered[dis->itemID]];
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

                if (selected) {
                    HBRUSH pbr = CreateSolidBrush(pal.accent);
                    HPEN ppen = CreatePen(PS_SOLID, 1, pal.accent);
                    HGDIOBJ ob2 = SelectObject(dc, pbr);
                    HGDIOBJ op2 = SelectObject(dc, ppen);
                    RoundRect(dc, card.left + 4, card.top + 9, card.left + 8, card.bottom - 9, 4, 4);
                    SelectObject(dc, ob2);
                    SelectObject(dc, op2);
                    DeleteObject(pbr);
                    DeleteObject(ppen);
                }

                SetBkMode(dc, TRANSPARENT);
                // Right-aligned desktop state pill + process pill
                RECT st_pill = {card.right - 122, card.top + 10, card.right - 10, card.bottom - 10};
                HBRUSH sb = CreateSolidBrush(pal.card_hover);
                HPEN sp = CreatePen(PS_SOLID, 1, pal.border);
                HGDIOBJ ob3 = SelectObject(dc, sb);
                HGDIOBJ op3 = SelectObject(dc, sp);
                RoundRect(dc, st_pill.left, st_pill.top, st_pill.right, st_pill.bottom, 6, 6);
                SelectObject(dc, ob3);
                SelectObject(dc, op3);
                DeleteObject(sb);
                DeleteObject(sp);

                HGDIOBJ of = SelectObject(dc, get_fluent_font(10, FW_SEMIBOLD));
                SetTextColor(dc, pal.text_muted);
                DrawTextW(dc, we.desktop_state.c_str(), -1, &st_pill, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                RECT proc_r = {card.right - 252, card.top + 6, card.right - 130, card.bottom - 6};
                SelectObject(dc, get_fluent_font(11, FW_NORMAL));
                SetTextColor(dc, pal.accent);
                DrawTextW(dc, we.exe_name.c_str(), -1, &proc_r, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                RECT title_r = {card.left + 16, card.top + 6, card.right - 260, card.bottom - 6};
                SelectObject(dc, get_fluent_font(13, FW_SEMIBOLD));
                SetTextColor(dc, pal.text);
                DrawTextW(dc, we.title.c_str(), -1, &title_r, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }

            if (dis->CtlID == ID_DK_SWITCH || dis->CtlID == ID_DK_NEW) {
                draw_fluent_button(dis, FluentBtnStyle::Accent, st->dark);
                return TRUE;
            }
            if (dis->CtlID == ID_DK_CLOSE || dis->CtlID == ID_DK_REFRESH) {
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

            // Header Cobalt Blue accent pill + Title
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
            RECT htr = {28, 12, kDkW - 60, 38};
            DrawTextW(dc, L"Virtual Desktops & Window Switcher", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            // Search box card with Cobalt Blue focus stroke
            draw_fluent_card(dc, kDkSearchRect, pal, 8, false);
            HPEN bpen = CreatePen(PS_SOLID, 2, pal.accent);
            HGDIOBJ obp = SelectObject(dc, bpen);
            MoveToEx(dc, kDkSearchRect.left + 6, kDkSearchRect.bottom - 1, nullptr);
            LineTo(dc, kDkSearchRect.right - 6, kDkSearchRect.bottom - 1);
            SelectObject(dc, obp);
            DeleteObject(bpen);
            draw_dk_search_glass(dc, kDkSearchRect.left + 14, (kDkSearchRect.top + kDkSearchRect.bottom) / 2, pal.text_muted);

            // Footer divider
            HPEN dpen = CreatePen(PS_SOLID, 1, pal.border);
            HGDIOBJ odp = SelectObject(dc, dpen);
            MoveToEx(dc, 14, 395, nullptr);
            LineTo(dc, kDkW - 14, 395);
            SelectObject(dc, odp);
            DeleteObject(dpen);

            // Status caption
            SetTextColor(dc, pal.text_muted);
            SelectObject(dc, get_fluent_font(11, FW_NORMAL));
            DrawTextW(dc, st->status_text.c_str(), -1, const_cast<RECT*>(&kDkStatusRect),
                      DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, of);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == VK_RETURN) switch_to_selected(st, hwnd);
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_DK_FILTER && HIWORD(wp) == EN_CHANGE) {
                rebuild_filtered_list(st);
                return 0;
            }
            if (id == ID_DK_LIST && HIWORD(wp) == LBN_DBLCLK) {
                switch_to_selected(st, hwnd);
                return 0;
            }
            switch (id) {
                case ID_DK_CLOSE:   DestroyWindow(hwnd); break;
                case ID_DK_REFRESH: reload_windows(st); break;
                case ID_DK_SWITCH:  switch_to_selected(st, hwnd); break;
                case ID_DK_MINIMIZE: {
                    HWND t = selected_target_hwnd(st);
                    if (t && IsWindow(t)) { ShowWindow(t, SW_MINIMIZE); reload_windows(st); }
                    break;
                }
                case ID_DK_CLOSEWIN: {
                    HWND t = selected_target_hwnd(st);
                    if (t && IsWindow(t)) { PostMessageW(t, WM_CLOSE, 0, 0); Sleep(100); reload_windows(st); }
                    break;
                }
                case ID_DK_PREV: send_win_ctrl_key(VK_LEFT);  DestroyWindow(hwnd); break;
                case ID_DK_NEXT: send_win_ctrl_key(VK_RIGHT); DestroyWindow(hwnd); break;
                case ID_DK_NEW:  send_win_ctrl_key('D');      DestroyWindow(hwnd); break;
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

int run_flyout_desktops(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = desk_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_DesktopsFlyout";
    RegisterClassExW(&wc);

    DeskState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST,
        wc.lpszClassName, L"Win32Bridge — Virtual Desktops & Window Switcher",
        WS_POPUP,
        0, 0, kDkW, kDkH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    center_window(hwnd);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
