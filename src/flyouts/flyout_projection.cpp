#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>

namespace w32b {

namespace {

enum ProjCtrl {
    ID_P_INTERNAL = 7201,
    ID_P_CLONE = 7202,
    ID_P_EXTEND = 7203,
    ID_P_EXTERNAL = 7204,
    ID_P_CLOSE = 7205,
};

constexpr int kProjW = 352;
constexpr int kProjH = 346;

struct ProjState {
    HINSTANCE hInst = nullptr;
    bool dark = false;
    int active_mode = 2; // Highlight Extend by default until user clicks
};

bool apply_topology(UINT32 flags) {
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (!u32) return false;
    using SetDispCfgFn = LONG(WINAPI*)(UINT32, const void*, UINT32, const void*, UINT32);
    auto fn = reinterpret_cast<SetDispCfgFn>(GetProcAddress(u32, "SetDisplayConfig"));
    if (!fn) return false;
    return fn(0, nullptr, 0, nullptr, 0x00000080U | flags) == ERROR_SUCCESS;
}

void draw_monitor_glyph(HDC dc, RECT box, int mode_idx, const FluentPalette& pal) {
    int cx = (box.left + box.right) / 2;
    int cy = (box.top + box.bottom) / 2;

    auto draw_screen = [&](int x, int y, int w, int h, bool lit) {
        HBRUSH br = CreateSolidBrush(lit ? pal.accent : pal.card_hover);
        HPEN pen = CreatePen(PS_SOLID, 1, lit ? pal.accent : pal.border_strong);
        HGDIOBJ ob = SelectObject(dc, br);
        HGDIOBJ op = SelectObject(dc, pen);
        RoundRect(dc, x, y, x + w, y + h, 4, 4);
        // Monitor stand stem + base
        MoveToEx(dc, x + w / 2, y + h, nullptr);
        LineTo(dc, x + w / 2, y + h + 3);
        MoveToEx(dc, x + w / 2 - 4, y + h + 3, nullptr);
        LineTo(dc, x + w / 2 + 5, y + h + 3);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
        DeleteObject(pen);
    };

    if (mode_idx == 0) {
        // PC screen only: single centered lit monitor
        draw_screen(cx - 11, cy - 9, 22, 15, true);
    } else if (mode_idx == 1) {
        // Duplicate: two overlapping lit monitors
        draw_screen(cx - 14, cy - 11, 18, 13, true);
        draw_screen(cx - 4,  cy - 5,  18, 13, true);
    } else if (mode_idx == 2) {
        // Extend: two side-by-side lit monitors
        draw_screen(cx - 18, cy - 8, 16, 13, true);
        draw_screen(cx + 2,  cy - 8, 16, 13, true);
    } else {
        // Second screen only: dimmed left + lit right monitor
        draw_screen(cx - 18, cy - 8, 16, 13, false);
        draw_screen(cx + 2,  cy - 8, 16, 13, true);
    }
}

LRESULT CALLBACK proj_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ProjState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<ProjState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            UserConfig cfg = load_config_file(get_config_path_utf8());
            st->dark = is_dark_theme_active(cfg.theme_mode);

            HWND b_close = CreateWindowExW(0, L"BUTTON", L"\u00D7",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                kProjW - 44, 10, 30, 28, hwnd, reinterpret_cast<HMENU>(ID_P_CLOSE), st->hInst, nullptr);

            const int bx = 14, bw = kProjW - 28, bh = 58, gap = 8;
            HWND b1 = CreateWindowExW(0, L"BUTTON", L"PC screen only",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, 64 + 0 * (bh + gap), bw, bh, hwnd, reinterpret_cast<HMENU>(ID_P_INTERNAL), st->hInst, nullptr);
            HWND b2 = CreateWindowExW(0, L"BUTTON", L"Duplicate",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, 64 + 1 * (bh + gap), bw, bh, hwnd, reinterpret_cast<HMENU>(ID_P_CLONE), st->hInst, nullptr);
            HWND b3 = CreateWindowExW(0, L"BUTTON", L"Extend",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, 64 + 2 * (bh + gap), bw, bh, hwnd, reinterpret_cast<HMENU>(ID_P_EXTEND), st->hInst, nullptr);
            HWND b4 = CreateWindowExW(0, L"BUTTON", L"Second screen only",
                WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, bx, 64 + 3 * (bh + gap), bw, bh, hwnd, reinterpret_cast<HMENU>(ID_P_EXTERNAL), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_close, L"Close Display Projection flyout (Esc).");
            add_tooltip(tip, hwnd, b1, L"Press 1 — Display only on your built-in or primary screen.");
            add_tooltip(tip, hwnd, b2, L"Press 2 — Mirror the exact same picture on both displays.");
            add_tooltip(tip, hwnd, b3, L"Press 3 — Span your Windows desktop across both screens.");
            add_tooltip(tip, hwnd, b4, L"Press 4 — Display only on your external monitor or projector.");
            return 0;
        }

        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (!st || !dis) break;
            FluentPalette pal = get_fluent_palette(st->dark);
            if (dis->CtlID == ID_P_CLOSE) {
                draw_fluent_button(dis, FluentBtnStyle::Subtle, st->dark);
                return TRUE;
            }

            int idx = static_cast<int>(dis->CtlID - ID_P_INTERNAL);
            if (idx >= 0 && idx < 4) {
                static const wchar_t* kSubs[4] = {
                    L"Use primary display only (Internal)",
                    L"Show the same desktop on both screens",
                    L"Expand desktop across multiple monitors",
                    L"Use external monitor or projector only"
                };
                static const wchar_t* kKeys[4] = {L"1", L"2", L"3", L"4"};
                bool active = (idx == st->active_mode);

                // Draw WinUI 3 ListCard base with space reserved on the left for vector monitor art
                draw_fluent_button(dis, FluentBtnStyle::ListCard, st->dark, active, L" ", kSubs[idx]);

                RECT r = dis->rcItem;
                int dy = (dis->itemState & ODS_SELECTED) ? 1 : 0;
                RECT icon_box = {r.left + 12, r.top + 8 + dy, r.left + 56, r.bottom - 8 + dy};
                draw_monitor_glyph(dis->hDC, icon_box, idx, pal);

                // Sleek rounded shortcut keycap badge on right
                RECT kcap = {r.right - 34, r.top + 17 + dy, r.right - 12, r.bottom - 17 + dy};
                HBRUSH kbr = CreateSolidBrush(pal.card_hover);
                HPEN kpen = CreatePen(PS_SOLID, 1, pal.border);
                HGDIOBJ ob = SelectObject(dis->hDC, kbr);
                HGDIOBJ op = SelectObject(dis->hDC, kpen);
                RoundRect(dis->hDC, kcap.left, kcap.top, kcap.right, kcap.bottom, 6, 6);
                SelectObject(dis->hDC, ob);
                SelectObject(dis->hDC, op);
                DeleteObject(kbr);
                DeleteObject(kpen);

                SetBkMode(dis->hDC, TRANSPARENT);
                SetTextColor(dis->hDC, pal.text_muted);
                HGDIOBJ of = SelectObject(dis->hDC, get_fluent_font(11, FW_SEMIBOLD));
                DrawTextW(dis->hDC, kKeys[idx], -1, &kcap, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(dis->hDC, of);
                return TRUE;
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

            // Cobalt Blue left pill + Header Title
            HBRUSH abr = CreateSolidBrush(pal.accent);
            HPEN ap = CreatePen(PS_SOLID, 1, pal.accent);
            HGDIOBJ ob = SelectObject(dc, abr);
            HGDIOBJ op = SelectObject(dc, ap);
            RoundRect(dc, 16, 16, 21, 32, 4, 4);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(abr);
            DeleteObject(ap);

            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, pal.text);
            HGDIOBJ of = SelectObject(dc, get_fluent_font(16, FW_SEMIBOLD));
            RECT htr = {28, 11, kProjW - 50, 36};
            DrawTextW(dc, L"Project Display", -1, &htr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

            SetTextColor(dc, pal.text_muted);
            SelectObject(dc, get_fluent_font(11, FW_NORMAL));
            RECT sr = {16, 39, kProjW - 16, 56};
            DrawTextW(dc, L"Choose a display topology or press 1\u20134 (Esc closes)", -1, &sr,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, of);

            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd);
            else if (wp == '1') SendMessageW(hwnd, WM_COMMAND, ID_P_INTERNAL, 0);
            else if (wp == '2') SendMessageW(hwnd, WM_COMMAND, ID_P_CLONE, 0);
            else if (wp == '3') SendMessageW(hwnd, WM_COMMAND, ID_P_EXTEND, 0);
            else if (wp == '4') SendMessageW(hwnd, WM_COMMAND, ID_P_EXTERNAL, 0);
            return 0;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(hwnd);
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_P_INTERNAL: apply_topology(0x00000001U); DestroyWindow(hwnd); break;
                case ID_P_CLONE:    apply_topology(0x00000002U); DestroyWindow(hwnd); break;
                case ID_P_EXTEND:   apply_topology(0x00000004U); DestroyWindow(hwnd); break;
                case ID_P_EXTERNAL: apply_topology(0x00000008U); DestroyWindow(hwnd); break;
                case ID_P_CLOSE:    DestroyWindow(hwnd); break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_flyout_projection(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = proj_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"W32B_ProjFlyout";
    RegisterClassExW(&wc);

    ProjState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"Project",
        WS_POPUP,
        0, 0, kProjW, kProjH, nullptr, nullptr, hInst, &st);
    apply_app_icon(hInst, hwnd);
    position_bottom_right_flyout(hwnd, kProjW, kProjH);
    apply_winui3_window_frame(hwnd, st.dark, true);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
