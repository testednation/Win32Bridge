#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/uri.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <cstdint>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum EmojiCtrl {
    ID_EM_FILTER = 7301,
    ID_EM_LIST = 7302,
    ID_EM_CLOSE = 7303,
};

struct GlyphEntry {
    uint32_t codepoint;
    const char* name;
    const char* category;
};

static const GlyphEntry kGlyphs[] = {
    {0x1F600, "grinning face smile",       "Smileys"},
    {0x1F602, "tears of joy laugh",        "Smileys"},
    {0x1F609, "winking face",              "Smileys"},
    {0x1F60E, "sunglasses cool",           "Smileys"},
    {0x1F914, "thinking face",             "Smileys"},
    {0x1F622, "crying face sad",           "Smileys"},
    {0x1F44D, "thumbs up ok",              "Gestures"},
    {0x1F44E, "thumbs down",               "Gestures"},
    {0x1F44F, "clapping hands",            "Gestures"},
    {0x1F64F, "folded hands thanks",       "Gestures"},
    {0x1F525, "fire hot",                  "Objects"},
    {0x2705,  "check mark green done",     "Symbols"},
    {0x274C,  "cross mark error x",        "Symbols"},
    {0x26A0,  "warning caution",           "Symbols"},
    {0x2B50,  "star favorite",             "Symbols"},
    {0x2764,  "red heart love",            "Symbols"},
    {0x2192,  "right arrow",               "Arrows"},
    {0x2190,  "left arrow",                "Arrows"},
    {0x2191,  "up arrow",                  "Arrows"},
    {0x2193,  "down arrow",                "Arrows"},
    {0x21D2,  "double right arrow implies","Arrows"},
    {0x2014,  "em dash",                   "Punctuation"},
    {0x2013,  "en dash",                   "Punctuation"},
    {0x2026,  "ellipsis",                  "Punctuation"},
    {0x00A9,  "copyright",                 "Symbols"},
    {0x00AE,  "registered trademark",      "Symbols"},
    {0x2122,  "trademark tm",              "Symbols"},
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
    {0x20AC,  "euro currency",             "Currency"},
    {0x00A3,  "pound sterling currency",   "Currency"},
    {0x00A5,  "yen currency",              "Currency"},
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
    HWND prev_fg = nullptr;
    HWND filter = nullptr;
    HWND list = nullptr;
    std::vector<size_t> visible;
};

void populate_glyphs(EmojiState* st, const std::string& filter_low) {
    SendMessageW(st->list, LB_RESETCONTENT, 0, 0);
    st->visible.clear();
    const size_t n = sizeof(kGlyphs) / sizeof(kGlyphs[0]);
    for (size_t i = 0; i < n; ++i) {
        if (!filter_low.empty()) {
            std::string hay = to_lower_ascii(std::string(kGlyphs[i].name) + " " + kGlyphs[i].category);
            if (hay.find(filter_low) == std::string::npos) continue;
        }
        st->visible.push_back(i);
        std::wstring line = codepoint_to_utf16(kGlyphs[i].codepoint) + L"   " +
                            utf8_to_wide(kGlyphs[i].name) + L"  [" +
                            utf8_to_wide(kGlyphs[i].category) + L"]";
        SendMessageW(st->list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
}

void insert_selected_glyph(EmojiState* st, HWND hwnd) {
    int sel = static_cast<int>(SendMessageW(st->list, LB_GETCURSEL, 0, 0));
    if (sel < 0 || static_cast<size_t>(sel) >= st->visible.size()) return;
    std::wstring glyph = codepoint_to_utf16(kGlyphs[st->visible[static_cast<size_t>(sel)]].codepoint);
    copy_text_to_clipboard(hwnd, glyph);
    ShowWindow(hwnd, SW_HIDE);
    if (st->prev_fg && IsWindow(st->prev_fg)) {
        SetForegroundWindow(st->prev_fg);
        Sleep(40);
        send_unicode_string(glyph);
    }
    DestroyWindow(hwnd);
}

LRESULT CALLBACK emoji_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<EmojiState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<EmojiState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND title = CreateWindowExW(0, L"STATIC", L"Type to filter, Enter/DblClick to insert:",
                WS_CHILD | WS_VISIBLE, 10, 8, 255, 20, hwnd, nullptr, st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"X", WS_CHILD | WS_VISIBLE,
                274, 5, 24, 22, hwnd, reinterpret_cast<HMENU>(ID_EM_CLOSE), st->hInst, nullptr);

            st->filter = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 10, 32, 288, 24,
                hwnd, reinterpret_cast<HMENU>(ID_EM_FILTER), st->hInst, nullptr);

            st->list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                10, 62, 288, 232, hwnd, reinterpret_cast<HMENU>(ID_EM_LIST), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            populate_glyphs(st, "");
            SetFocus(st->filter);
            return 0;
        }

        case WM_COMMAND:
            if (LOWORD(wp) == ID_EM_CLOSE) {
                DestroyWindow(hwnd);
            } else if (LOWORD(wp) == ID_EM_FILTER && HIWORD(wp) == EN_CHANGE) {
                wchar_t buf[128] = {};
                GetWindowTextW(st->filter, buf, 127);
                populate_glyphs(st, to_lower_ascii(wide_to_utf8(buf)));
            } else if (LOWORD(wp) == ID_EM_LIST && HIWORD(wp) == LBN_DBLCLK) {
                insert_selected_glyph(st, hwnd);
            }
            return 0;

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
    wc.lpfnWndProc = emoji_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_EmojiFlyout";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Emoji Picker",
        WS_POPUP | WS_BORDER,
        0, 0, 310, 306, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst, L"Emoji & Symbol Picker", L"", true);
    position_bottom_right_flyout(hwnd, 310, 306 + kCompactHeaderH);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
