#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum EmojiCtrl {
    ID_EM_FILTER = 7301,
    ID_EM_CLOSE = 7303,
    ID_EM_INSERT = 7304,
    ID_EM_CAT_ALL = 7310,
    ID_EM_CAT_SMILE = 7311,
    ID_EM_CAT_SYM = 7312,
    ID_EM_CAT_ARROW = 7313,
    ID_EM_CAT_MATH = 7314,
};

constexpr int kEmW = 376;
constexpr int kEmH = 442;
constexpr RECT kEmSearchRect = {14, 48, kEmW - 14, 80};
constexpr RECT kEmGridCard   = {14, 122, kEmW - 14, 376};
constexpr RECT kEmFooterCard = {14, 384, kEmW - 14, 428};
constexpr int kGridCols = 6;
constexpr int kGridRows = 4;

struct GlyphEntry {
    uint32_t codepoint;
    const char* name;
    const char* category;
};

// Crisp universal BMP symbols & smileys first (render cleanly everywhere including Wine/Win7/10/11),
// followed by extended symbols & SMP emoji for Windows 10/11!
static const GlyphEntry kGlyphs[] = {
    {0x263A,  "smiling face happy",        "Smileys"},
    {0x2665,  "heart love",                "Symbols"},
    {0x266A,  "music note",                "Symbols"},
    {0x2660,  "spade suit",                "Symbols"},
    {0x2663,  "club suit",                 "Symbols"},
    {0x2666,  "diamond suit",              "Symbols"},

    {0x2192,  "right arrow",               "Arrows"},
    {0x2190,  "left arrow",                "Arrows"},
    {0x2191,  "up arrow",                  "Arrows"},
    {0x2193,  "down arrow",                "Arrows"},
    {0x2194,  "left right arrow",          "Arrows"},
    {0x2195,  "up down arrow",             "Arrows"},

    {0x00B0,  "degree celsius fahrenheit", "Math"},
    {0x00B1,  "plus minus",                "Math"},
    {0x00D7,  "multiply times",            "Math"},
    {0x00F7,  "divide",                    "Math"},
    {0x2248,  "approximately equal",       "Math"},
    {0x2260,  "not equal",                 "Math"},

    {0x2264,  "less than or equal",        "Math"},
    {0x2265,  "greater than or equal",     "Math"},
    {0x221E,  "infinity",                  "Math"},
    {0x03BC,  "micro mu",                  "Math"},
    {0x03C0,  "pi",                        "Math"},
    {0x20AC,  "euro currency",             "Symbols"},

    {0x00A9,  "copyright",                 "Symbols"},
    {0x00AE,  "registered trademark",      "Symbols"},
    {0x2122,  "trademark tm",              "Symbols"},
    {0x00A3,  "pound sterling currency",   "Symbols"},
    {0x00A5,  "yen currency",              "Symbols"},
    {0x2014,  "em dash",                   "Symbols"},

    {0x2026,  "ellipsis",                  "Symbols"},
    {0x00A7,  "section sign",              "Symbols"},
    {0x03A9,  "omega ohm",                 "Math"},
    {0x221A,  "square root radical",       "Math"},
    {0x00BD,  "one half fraction",         "Math"},
    {0x2022,  "bullet dot",                "Symbols"},

    {0x2605,  "star favorite",             "Symbols"},
    {0x2713,  "check mark done ok",        "Symbols"},
    {0x2717,  "cross mark cancel x",       "Symbols"},
    {0x26A0,  "warning caution alert",     "Symbols"},
    {0x21D2,  "double right arrow implies","Arrows"},
    {0x2600,  "sun bright light",          "Smileys"},
    {0x1F600, "grinning face smile",       "Smileys"},
    {0x1F602, "tears of joy laugh",        "Smileys"},
    {0x1F609, "winking face",              "Smileys"},
    {0x1F60E, "sunglasses cool",           "Smileys"},
    {0x1F914, "thinking face",             "Smileys"},
    {0x1F44D, "thumbs up ok",              "Smileys"},
    {0x1F525, "fire hot",                  "Symbols"},
    {0x2705,  "check mark green done",     "Symbols"},
    {0x274C,  "cross mark error x",        "Symbols"},
    {0x2B50,  "glowing star favorite",     "Symbols"},
};

std::wstring codepoint_to_utf16(uint32_t cp) {
    std::wstring out;
    if (cp <= 0xFFFF) {
        out.push_back(static_cast<wchar_t>(cp));
    } else {
        cp -= 0x10000;
        out.push_back(static_cast<wchar_t>(0xD800 | (cp >> 10)));
        out.push_back(static_cast<wchar_t>(0xDC00 | (cp & 0x3FF)));
    }
    return out;
}

void send_unicode_string(const std::wstring& s) {
    std::vector<INPUT> inputs;
    for (wchar_t ch : s) {
        INPUT down = {};
        down.type = INPUT_KEYBOARD;
        down.ki.wScan = ch;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        inputs.push_back(down);
        inputs.push_back(up);
    }
    if (!inputs.empty()) {
        SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    }
}

struct EmojiState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND prev_fg = nullptr;
    HWND filter = nullptr;
    HWND cat_btns[5] = {};
    bool dark = false;
    HBRUSH input_brush = nullptr;
    int active_cat = 0; // 0=All, 1=Smileys, 2=Symbols, 3=Arrows, 4=Math
    int sel_idx = 0;
    int scroll_row = 0;
    std::vector<size_t> visible;

    ~EmojiState() {
        if (input_brush) DeleteObject(input_brush);
    }
};

void populate_glyphs(EmojiState* st) {
    st->visible.clear();
    wchar_t buf[128] = {};
    if (st->filter) GetWindowTextW(st->filter, buf, 127);
    std::string filter_low = to_lower_ascii(wide_to_utf8(buf));

    static const char* kCatNames[5] = {"", "Smileys", "Symbols", "Arrows", "Math"};
    const char* req_cat = (st->active_cat >= 1 && st->active_cat <= 4) ? kCatNames[st->active_cat] : "";

    const size_t n = sizeof(kGlyphs) / sizeof(kGlyphs[0]);
    for (size_t i = 0; i < n; ++i) {
        if (req_cat[0] && std::string(kGlyphs[i].category) != req_cat) continue;
        if (!filter_low.empty()) {
            std::string hay = to_lower_ascii(std::string(kGlyphs[i].name) + " " + kGlyphs[i].category);
            if (hay.find(filter_low) == std::string::npos) continue;
        }
        st->visible.push_back(i);
    }

    st->sel_idx = st->visible.empty() ? -1 : 0;
    st->scroll_row = 0;
    if (st->hwnd) {
        InvalidateRect(st->hwnd, &kEmGridCard, FALSE);
        InvalidateRect(st->hwnd, &kEmFooterCard, FALSE);
    }
}

RECT glyph_cell_rect(int col, int row) {
    const int pad_x = 10, pad_y = 10;
    const int cell_w = 52, cell_h = 56, gap = 4;
    int x = kEmGridCard.left + pad_x + col * (cell_w + gap);
    int y = kEmGridCard.top + pad_y + row * (cell_h + gap);
    return RECT{x, y, x + cell_w, y + cell_h};
}

int hit_test_glyph(const EmojiState* st, POINT pt) {
    if (!PtInRect(&kEmGridCard, pt)) return -1;
    for (int r = 0; r < kGridRows; ++r) {
        for (int c = 0; c < kGridCols; ++c) {
            RECT cr = glyph_cell_rect(c, r);
            if (PtInRect(&cr, pt)) {
                int idx = (st->scroll_row + r) * kGridCols + c;
                if (idx >= 0 && static_cast<size_t>(idx) < st->visible.size()) return idx;
            }
        }
    }
    return -1;
}

void insert_selected_glyph(EmojiState* st, HWND hwnd) {
    if (st->sel_idx < 0 || static_cast<size_t>(st->sel_idx) >= st->visible.size()) return;
    std::wstring glyph = codepoint_to_utf16(kGlyphs[st->visible[static_cast<size_t>(st->sel_idx)]].codepoint);
    copy_text_to_clipboard(hwnd, glyph);
    ShowWindow(hwnd, SW_HIDE);
    if (st->prev_fg && IsWindow(st->prev_fg)) {
        SetForegroundWindow(st->prev_fg);
        Sleep(40);
        send_unicode_string(glyph);
    }
    DestroyWindow(hwnd);
}

void draw_em_search_glass(HDC dc, int cx, int cy, COLORREF col) {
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

LRESULT CALLBACK emoji_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<EmojiState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<EmojiState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);
            FluentPalette pal = get_fluent_palette(st->dark);
            st->input_brush = CreateSolidBrush(pal.input_bg);

            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kEmW - 44, 11, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_EM_CLOSE), st->hInst, nullptr);

            st->filter = CreateWindowExW(0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                40, 56, kEmW - 64, 18, hwnd, reinterpret_cast<HMENU>(ID_EM_FILTER), st->hInst, nullptr);
            SendMessageW(st->filter, WM_SETFONT, reinterpret_cast<WPARAM>(get_fluent_font(13, FW_NORMAL)), TRUE);
            SendMessageW(st->filter, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search emoji & symbols..."));

            static const wchar_t* kCats[5] = {L"All", L"Smileys", L"Symbols", L"Arrows", L"Math"};
            const int widths[5] = {46, 72, 74, 70, 62};
            int cx = 14;
            for (int i = 0; i < 5; ++i) {
                st->cat_btns[i] = CreateWindowExW(0, L"BUTTON", kCats[i],
                    WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                    cx, 88, widths[i], 26, hwnd,
                    reinterpret_cast<HMENU>(static_cast<UINT_PTR>(ID_EM_CAT_ALL + i)), st->hInst, nullptr);
                cx += widths[i] + 6;
            }

            HWND b_ins = CreateWindowExW(0, L"BUTTON", L"Insert",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kEmW - 90, 391, 68, 30, hwnd, reinterpret_cast<HMENU>(ID_EM_INSERT), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_close, L"Close Emoji & Symbol Picker (Esc).");
            add_tooltip(tip, hwnd, st->filter, L"Filter glyphs by keyword (e.g. arrow, heart, pi, degree).");
            add_tooltip(tip, hwnd, b_ins, L"Copy and insert the selected symbol into the active window.");

            populate_glyphs(st);
            SetFocus(st->filter);
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            UINT id = dis->CtlID;
            if (id == ID_EM_CLOSE) {
                draw_fluent_button(dis, FluentBtnStyle::Subtle, st->dark);
                return TRUE;
            }
            if (id == ID_EM_INSERT) {
                // Insert sits on top of footer card — paint clean rounded Cobalt Blue pill with card corners
                FluentPalette pal = get_fluent_palette(st->dark);
                HDC dc = dis->hDC;
                RECT r = dis->rcItem;
                HBRUSH cbr = CreateSolidBrush(pal.card);
                FillRect(dc, &r, cbr);
                DeleteObject(cbr);
                bool pressed = (dis->itemState & ODS_SELECTED) != 0;
                HBRUSH abr = CreateSolidBrush(pressed ? pal.accent_hover : pal.accent);
                HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
                HGDIOBJ ob = SelectObject(dc, abr);
                HGDIOBJ op = SelectObject(dc, ap);
                RoundRect(dc, r.left, r.top, r.right, r.bottom, 8, 8);
                SelectObject(dc, ob);
                SelectObject(dc, op);
                DeleteObject(abr);
                DeleteObject(ap);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, pal.accent_text);
                HGDIOBJ of = SelectObject(dc, get_fluent_font(12, FW_SEMIBOLD));
                DrawTextW(dc, L"Insert", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(dc, of);
                return TRUE;
            }
            if (id >= ID_EM_CAT_ALL && id <= ID_EM_CAT_MATH) {
                int idx = static_cast<int>(id - ID_EM_CAT_ALL);
                draw_fluent_button(dis, (idx == st->active_cat) ? FluentBtnStyle::Accent : FluentBtnStyle::Standard, st->dark);
                return TRUE;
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
            RECT htr = {28, 12, kEmW - 50, 38};
            DrawTextW(dc, L"Emoji & Symbols", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            // Rounded Fluent Search Box with Cobalt Blue bottom accent line
            draw_fluent_card(dc, kEmSearchRect, pal, 8, false);
            HPEN bpen = CreatePen(PS_SOLID, 2, pal.accent);
            HGDIOBJ obp = SelectObject(dc, bpen);
            MoveToEx(dc, kEmSearchRect.left + 6, kEmSearchRect.bottom - 1, nullptr);
            LineTo(dc, kEmSearchRect.right - 6, kEmSearchRect.bottom - 1);
            SelectObject(dc, obp);
            DeleteObject(bpen);
            draw_em_search_glass(dc, kEmSearchRect.left + 14, (kEmSearchRect.top + kEmSearchRect.bottom) / 2, pal.text_muted);

            // Elevated Grid Card
            draw_fluent_card(dc, kEmGridCard, pal, 12, false);

            if (st->visible.empty()) {
                SetTextColor(dc, pal.text_muted);
                SelectObject(dc, get_fluent_font(12, FW_NORMAL));
                RECT nr = kEmGridCard;
                DrawTextW(dc, L"No matching symbols found", -1, &nr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            } else {
                for (int r = 0; r < kGridRows; ++r) {
                    for (int c = 0; c < kGridCols; ++c) {
                        int idx = (st->scroll_row + r) * kGridCols + c;
                        if (idx < 0 || static_cast<size_t>(idx) >= st->visible.size()) continue;
                        RECT cr = glyph_cell_rect(c, r);
                        bool sel = (idx == st->sel_idx);

                        HBRUSH cbr = CreateSolidBrush(sel ? pal.accent : pal.card_hover);
                        HPEN cpen = CreatePen(PS_SOLID, 1, sel ? pal.accent : pal.border);
                        HGDIOBJ ob2 = SelectObject(dc, cbr);
                        HGDIOBJ op2 = SelectObject(dc, cpen);
                        RoundRect(dc, cr.left, cr.top, cr.right, cr.bottom, 8, 8);
                        SelectObject(dc, ob2);
                        SelectObject(dc, op2);
                        DeleteObject(cbr);
                        DeleteObject(cpen);

                        std::wstring g = codepoint_to_utf16(kGlyphs[st->visible[static_cast<size_t>(idx)]].codepoint);
                        SetTextColor(dc, sel ? pal.accent_text : pal.text);
                        SelectObject(dc, get_fluent_font(22, FW_NORMAL));
                        DrawTextW(dc, g.c_str(), -1, &cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    }
                }
            }

            // Elevated Footer Preview Card
            draw_fluent_card(dc, kEmFooterCard, pal, 10, false);
            if (st->sel_idx >= 0 && static_cast<size_t>(st->sel_idx) < st->visible.size()) {
                const auto& ge = kGlyphs[st->visible[static_cast<size_t>(st->sel_idx)]];
                std::wstring g = codepoint_to_utf16(ge.codepoint);
                RECT gr = {kEmFooterCard.left + 10, kEmFooterCard.top + 4, kEmFooterCard.left + 44, kEmFooterCard.bottom - 4};
                SetTextColor(dc, pal.accent);
                SelectObject(dc, get_fluent_font(22, FW_NORMAL));
                DrawTextW(dc, g.c_str(), -1, &gr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

                RECT nmr = {kEmFooterCard.left + 48, kEmFooterCard.top + 6, kEmW - 96, kEmFooterCard.top + 24};
                SetTextColor(dc, pal.text);
                SelectObject(dc, get_fluent_font(12, FW_SEMIBOLD));
                DrawTextW(dc, utf8_to_wide(ge.name).c_str(), -1, &nmr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

                RECT catr = {kEmFooterCard.left + 48, kEmFooterCard.top + 23, kEmW - 96, kEmFooterCard.bottom - 5};
                SetTextColor(dc, pal.text_muted);
                SelectObject(dc, get_fluent_font(10, FW_NORMAL));
                std::wstring hint = utf8_to_wide(ge.category) + L"  \u2022  Double-click or Enter to insert";
                DrawTextW(dc, hint.c_str(), -1, &catr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            }

            SelectObject(dc, of);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_LBUTTONDOWN: {
            if (!st) break;
            POINT pt = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            int hit = hit_test_glyph(st, pt);
            if (hit >= 0) {
                st->sel_idx = hit;
                InvalidateRect(hwnd, &kEmGridCard, FALSE);
                InvalidateRect(hwnd, &kEmFooterCard, FALSE);
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            if (!st) break;
            POINT pt = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            int hit = hit_test_glyph(st, pt);
            if (hit >= 0) {
                st->sel_idx = hit;
                insert_selected_glyph(st, hwnd);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (!st || st->visible.empty()) break;
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            int total_rows = static_cast<int>((st->visible.size() + kGridCols - 1) / kGridCols);
            int max_scroll = std::max(0, total_rows - kGridRows);
            st->scroll_row = std::max(0, std::min(max_scroll, st->scroll_row + (delta < 0 ? 1 : -1)));
            InvalidateRect(hwnd, &kEmGridCard, FALSE);
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == ID_EM_CLOSE) {
                DestroyWindow(hwnd);
            } else if (id == ID_EM_INSERT) {
                insert_selected_glyph(st, hwnd);
            } else if (id == ID_EM_FILTER && HIWORD(wp) == EN_CHANGE) {
                populate_glyphs(st);
            } else if (id >= ID_EM_CAT_ALL && id <= ID_EM_CAT_MATH) {
                st->active_cat = id - ID_EM_CAT_ALL;
                for (int i = 0; i < 5; ++i) {
                    if (st->cat_btns[i]) InvalidateRect(st->cat_btns[i], nullptr, FALSE);
                }
                populate_glyphs(st);
            }
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == VK_RETURN) insert_selected_glyph(st, hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_emoji(HINSTANCE hInst, const std::wstring&) {
    EmojiState st;
    st.hInst = hInst;
    st.prev_fg = GetForegroundWindow();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = emoji_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_EmojiFlyout";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Emoji Picker",
        WS_POPUP,
        0, 0, kEmW, kEmH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    position_bottom_right_flyout(hwnd, kEmW, kEmH);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
