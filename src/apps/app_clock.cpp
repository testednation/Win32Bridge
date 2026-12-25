#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <cstdlib>
#include <string>

namespace w32b {

namespace {

enum ClockCtrl {
    ID_CLK_LOCAL = 8101,
    ID_CLK_WORLD = 8102,
    ID_SW_DISPLAY = 8103,
    ID_SW_START = 8104,
    ID_SW_LAP = 8105,
    ID_SW_RESET = 8106,
    ID_SW_LAPS = 8107,
    ID_TM_MIN = 8108,
    ID_TM_SEC = 8109,
    ID_TM_DISPLAY = 8110,
    ID_TM_START = 8111,
    ID_TM_RESET = 8112,
};

struct ClockState {
    HINSTANCE hInst = nullptr;
    HFONT big_font = nullptr;
    HWND lbl_local = nullptr;
    HWND lbl_world = nullptr;

    // Stopwatch
    HWND lbl_sw = nullptr;
    HWND btn_sw_start = nullptr;
    HWND lb_laps = nullptr;
    bool sw_running = false;
    LARGE_INTEGER freq = {};
    LARGE_INTEGER sw_start_tick = {};
    double sw_accum_sec = 0.0;

    // Timer
    HWND edit_min = nullptr;
    HWND edit_sec = nullptr;
    HWND lbl_tm = nullptr;
    HWND btn_tm_start = nullptr;
    bool tm_running = false;
    int tm_remaining_sec = 300;
    ULONGLONG tm_last_tick = 0;

    ~ClockState() {
        if (big_font) DeleteObject(big_font);
    }
};

std::wstring fmt_hms_ms(double total_sec) {
    if (total_sec < 0) total_sec = 0;
    int ms = static_cast<int>((total_sec - static_cast<long long>(total_sec)) * 100.0);
    long long secs = static_cast<long long>(total_sec);
    long long h = secs / 3600;
    long long m = (secs % 3600) / 60;
    long long s = secs % 60;
    wchar_t buf[64] = {};
    swprintf(buf, 64, L"%02lld:%02lld:%02lld.%02d", h, m, s, ms);
    return buf;
}

std::wstring fmt_mmss(int secs) {
    if (secs < 0) secs = 0;
    int h = secs / 3600;
    int m = (secs % 3600) / 60;
    int s = secs % 60;
    wchar_t buf[32] = {};
    swprintf(buf, 32, L"%02d:%02d:%02d", h, m, s);
    return buf;
}

double current_sw_seconds(const ClockState* st) {
    double t = st->sw_accum_sec;
    if (st->sw_running && st->freq.QuadPart > 0) {
        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        t += static_cast<double>(now.QuadPart - st->sw_start_tick.QuadPart) / static_cast<double>(st->freq.QuadPart);
    }
    return t;
}

void update_clocks(ClockState* st, HWND hwnd) {
    SYSTEMTIME lt = {}, utc = {};
    GetLocalTime(&lt);
    GetSystemTime(&utc);
    wchar_t buf[128] = {};
    swprintf(buf, 128, L"Local: %04u-%02u-%02u  %02u:%02u:%02u   |   UTC: %02u:%02u:%02u",
             lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond,
             utc.wHour, utc.wMinute, utc.wSecond);
    SetWindowTextW(st->lbl_local, buf);

    auto tz_hour = [&](int offset) {
        int h = (static_cast<int>(utc.wHour) + offset + 24) % 24;
        return h;
    };
    wchar_t wbuf[160] = {};
    swprintf(wbuf, 160, L"New York (UTC-5): %02d:%02u   |   London (UTC+0): %02d:%02u   |   Tokyo (UTC+9): %02d:%02u",
             tz_hour(-5), utc.wMinute, tz_hour(0), utc.wMinute, tz_hour(9), utc.wMinute);
    SetWindowTextW(st->lbl_world, wbuf);

    SetWindowTextW(st->lbl_sw, fmt_hms_ms(current_sw_seconds(st)).c_str());

    if (st->tm_running) {
        ULONGLONG now = get_tick_ms64();
        if (now - st->tm_last_tick >= 1000) {
            int elapsed = static_cast<int>((now - st->tm_last_tick) / 1000);
            st->tm_last_tick += static_cast<ULONGLONG>(elapsed) * 1000;
            st->tm_remaining_sec -= elapsed;
            if (st->tm_remaining_sec <= 0) {
                st->tm_remaining_sec = 0;
                st->tm_running = false;
                SetWindowTextW(st->btn_tm_start, L"Start Timer");
                SetWindowTextW(st->lbl_tm, L"00:00:00");
                MessageBeep(MB_ICONEXCLAMATION);
                MessageBoxW(hwnd, L"Countdown Timer Finished!", L"Win32Bridge Clock", MB_OK | MB_ICONINFORMATION);
                return;
            }
            SetWindowTextW(st->lbl_tm, fmt_mmss(st->tm_remaining_sec).c_str());
        }
    }
}

LRESULT CALLBACK clock_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<ClockState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<ClockState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
            QueryPerformanceFrequency(&st->freq);
            st->big_font = CreateFontW(-28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");

            st->lbl_local = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                14, 12, 540, 22, hwnd, reinterpret_cast<HMENU>(ID_CLK_LOCAL), st->hInst, nullptr);
            st->lbl_world = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE,
                14, 36, 540, 20, hwnd, reinterpret_cast<HMENU>(ID_CLK_WORLD), st->hInst, nullptr);

            // Stopwatch group
            CreateWindowExW(0, L"BUTTON", L"Stopwatch", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                14, 66, 260, 260, hwnd, nullptr, st->hInst, nullptr);
            st->lbl_sw = CreateWindowExW(0, L"STATIC", L"00:00:00.00", WS_CHILD | WS_VISIBLE | SS_CENTER,
                26, 92, 236, 36, hwnd, reinterpret_cast<HMENU>(ID_SW_DISPLAY), st->hInst, nullptr);
            st->btn_sw_start = CreateWindowExW(0, L"BUTTON", L"Start", WS_CHILD | WS_VISIBLE,
                26, 138, 74, 28, hwnd, reinterpret_cast<HMENU>(ID_SW_START), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Lap", WS_CHILD | WS_VISIBLE,
                107, 138, 74, 28, hwnd, reinterpret_cast<HMENU>(ID_SW_LAP), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Reset", WS_CHILD | WS_VISIBLE,
                188, 138, 74, 28, hwnd, reinterpret_cast<HMENU>(ID_SW_RESET), st->hInst, nullptr);
            st->lb_laps = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL, 26, 174, 236, 140,
                hwnd, reinterpret_cast<HMENU>(ID_SW_LAPS), st->hInst, nullptr);

            // Countdown Timer group
            CreateWindowExW(0, L"BUTTON", L"Countdown Timer", WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
                288, 66, 260, 260, hwnd, nullptr, st->hInst, nullptr);
            st->lbl_tm = CreateWindowExW(0, L"STATIC", L"00:05:00", WS_CHILD | WS_VISIBLE | SS_CENTER,
                300, 92, 236, 36, hwnd, reinterpret_cast<HMENU>(ID_TM_DISPLAY), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Min:", WS_CHILD | WS_VISIBLE, 306, 142, 36, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_min = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"5", WS_CHILD | WS_VISIBLE | ES_NUMBER,
                346, 138, 56, 24, hwnd, reinterpret_cast<HMENU>(ID_TM_MIN), st->hInst, nullptr);
            CreateWindowExW(0, L"STATIC", L"Sec:", WS_CHILD | WS_VISIBLE, 418, 142, 36, 20, hwnd, nullptr, st->hInst, nullptr);
            st->edit_sec = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"0", WS_CHILD | WS_VISIBLE | ES_NUMBER,
                458, 138, 56, 24, hwnd, reinterpret_cast<HMENU>(ID_TM_SEC), st->hInst, nullptr);

            st->btn_tm_start = CreateWindowExW(0, L"BUTTON", L"Start Timer", WS_CHILD | WS_VISIBLE,
                306, 180, 110, 30, hwnd, reinterpret_cast<HMENU>(ID_TM_START), st->hInst, nullptr);
            CreateWindowExW(0, L"BUTTON", L"Reset", WS_CHILD | WS_VISIBLE,
                426, 180, 100, 30, hwnd, reinterpret_cast<HMENU>(ID_TM_RESET), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->lbl_local, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            SendMessageW(st->lbl_sw, WM_SETFONT, reinterpret_cast<WPARAM>(st->big_font), TRUE);
            SendMessageW(st->lbl_tm, WM_SETFONT, reinterpret_cast<WPARAM>(st->big_font), TRUE);

            SetTimer(hwnd, 1, 50, nullptr);
            update_clocks(st, hwnd);
            return 0;
        }

        case WM_TIMER:
            update_clocks(st, hwnd);
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_SW_START:
                    if (!st->sw_running) {
                        QueryPerformanceCounter(&st->sw_start_tick);
                        st->sw_running = true;
                        SetWindowTextW(st->btn_sw_start, L"Pause");
                    } else {
                        st->sw_accum_sec = current_sw_seconds(st);
                        st->sw_running = false;
                        SetWindowTextW(st->btn_sw_start, L"Start");
                    }
                    break;
                case ID_SW_LAP: {
                    int n = static_cast<int>(SendMessageW(st->lb_laps, LB_GETCOUNT, 0, 0)) + 1;
                    std::wstring row = L"Lap " + std::to_wstring(n) + L"  —  " + fmt_hms_ms(current_sw_seconds(st));
                    SendMessageW(st->lb_laps, LB_INSERTSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
                    break;
                }
                case ID_SW_RESET:
                    st->sw_running = false;
                    st->sw_accum_sec = 0.0;
                    SetWindowTextW(st->btn_sw_start, L"Start");
                    SendMessageW(st->lb_laps, LB_RESETCONTENT, 0, 0);
                    SetWindowTextW(st->lbl_sw, L"00:00:00.00");
                    break;
                case ID_TM_START:
                    if (!st->tm_running) {
                        if (st->tm_remaining_sec <= 0) {
                            wchar_t mb[32] = {}, sb[32] = {};
                            GetWindowTextW(st->edit_min, mb, 31);
                            GetWindowTextW(st->edit_sec, sb, 31);
                            st->tm_remaining_sec = static_cast<int>(wcstol(mb, nullptr, 10) * 60 + wcstol(sb, nullptr, 10));
                        }
                        if (st->tm_remaining_sec > 0) {
                            st->tm_last_tick = get_tick_ms64();
                            st->tm_running = true;
                            SetWindowTextW(st->btn_tm_start, L"Pause");
                        }
                    } else {
                        st->tm_running = false;
                        SetWindowTextW(st->btn_tm_start, L"Resume");
                    }
                    break;
                case ID_TM_RESET: {
                    st->tm_running = false;
                    wchar_t mb[32] = {}, sb[32] = {};
                    GetWindowTextW(st->edit_min, mb, 31);
                    GetWindowTextW(st->edit_sec, sb, 31);
                    st->tm_remaining_sec = static_cast<int>(wcstol(mb, nullptr, 10) * 60 + wcstol(sb, nullptr, 10));
                    SetWindowTextW(st->btn_tm_start, L"Start Timer");
                    SetWindowTextW(st->lbl_tm, fmt_mmss(st->tm_remaining_sec).c_str());
                    break;
                }
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_app_clock(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = clock_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_ClockApp";
    RegisterClassExW(&wc);

    ClockState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Clock, Stopwatch & Timer",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 578, 374, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Clock, Stopwatch & Timer",
        L"High-precision lap stopwatch, countdown alarm timer & Local/UTC/World clock",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
