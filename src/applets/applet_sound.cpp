#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <psapi.h>
#include <cmath>
#include <string>
#include <vector>

namespace w32b {

namespace {

enum SoundCtrl {
    ID_MASTER_SLIDER = 2001,
    ID_MASTER_MUTE = 2002,
    ID_MASTER_LABEL = 2003,
    ID_LV_SESSIONS = 2004,
    ID_APP_SLIDER = 2005,
    ID_APP_MUTE = 2006,
    ID_BTN_REFRESH = 2007,
    ID_BTN_MMSYS = 2008,
    ID_BTN_SNDVOL = 2009,
    ID_LBL_DEVICE = 2010,
};

struct SessionEntry {
    DWORD pid = 0;
    std::wstring name;
    float volume = 1.0f;
    bool muted = false;
    ISimpleAudioVolume* simple_vol = nullptr;
};

struct SoundState {
    HINSTANCE hInst = nullptr;
    HWND lbl_device = nullptr;
    HWND master_slider = nullptr;
    HWND master_mute = nullptr;
    HWND master_label = nullptr;
    HWND lv_sessions = nullptr;
    HWND app_slider = nullptr;
    HWND app_mute = nullptr;

    IAudioEndpointVolume* ep_vol = nullptr;
    std::vector<SessionEntry> sessions;

    void release_com() {
        for (auto& s : sessions) {
            if (s.simple_vol) s.simple_vol->Release();
        }
        sessions.clear();
        if (ep_vol) {
            ep_vol->Release();
            ep_vol = nullptr;
        }
    }
    ~SoundState() { release_com(); }
};

std::wstring get_process_name_by_pid(DWORD pid) {
    if (pid == 0) return L"System Sounds";
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) return L"PID " + std::to_wstring(pid);
    wchar_t path[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring name = L"PID " + std::to_wstring(pid);
    if (QueryFullProcessImageNameW(hp, 0, path, &sz)) {
        std::wstring full(path, sz);
        size_t pos = full.find_last_of(L"\\/");
        name = (pos != std::wstring::npos) ? full.substr(pos + 1) : full;
    }
    CloseHandle(hp);
    return name;
}

void reload_wasapi(SoundState* st) {
    st->release_com();
    ListView_DeleteAllItems(st->lv_sessions);

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        SetWindowTextW(st->lbl_device, L"Default Output: (WASAPI unavailable)");
        return;
    }

    IMMDevice* device = nullptr;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    if (SUCCEEDED(hr) && device) {
        IPropertyStore* props = nullptr;
        std::wstring dev_name = L"Default Playback Device";
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) && props) {
            static const PROPERTYKEY kPkeyFriendly = {
                {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14
            };
            PROPVARIANT pv;
            PropVariantInit(&pv);
            if (SUCCEEDED(props->GetValue(kPkeyFriendly, &pv)) && pv.vt == VT_LPWSTR && pv.pwszVal) {
                dev_name = pv.pwszVal;
            }
            PropVariantClear(&pv);
            props->Release();
        }
        SetWindowTextW(st->lbl_device, (L"Default Output: " + dev_name).c_str());

        if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                                       reinterpret_cast<void**>(&st->ep_vol))) && st->ep_vol) {
            float scalar = 0.0f;
            BOOL muted = FALSE;
            st->ep_vol->GetMasterVolumeLevelScalar(&scalar);
            st->ep_vol->GetMute(&muted);
            int pct = static_cast<int>(std::lround(scalar * 100.0f));
            SendMessageW(st->master_slider, TBM_SETPOS, TRUE, pct);
            SendMessageW(st->master_mute, BM_SETCHECK, muted ? BST_CHECKED : BST_UNCHECKED, 0);
            SetWindowTextW(st->master_label, (std::to_wstring(pct) + L"%").c_str());
        }

        IAudioSessionManager2* mgr = nullptr;
        if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                       reinterpret_cast<void**>(&mgr))) && mgr) {
            IAudioSessionEnumerator* s_enum = nullptr;
            if (SUCCEEDED(mgr->GetSessionEnumerator(&s_enum)) && s_enum) {
                int count = 0;
                s_enum->GetCount(&count);
                for (int i = 0; i < count; ++i) {
                    IAudioSessionControl* ctrl = nullptr;
                    if (FAILED(s_enum->GetSession(i, &ctrl)) || !ctrl) continue;

                    IAudioSessionControl2* ctrl2 = nullptr;
                    ISimpleAudioVolume* svol = nullptr;
                    DWORD pid = 0;
                    if (SUCCEEDED(ctrl->QueryInterface(__uuidof(IAudioSessionControl2), reinterpret_cast<void**>(&ctrl2))) && ctrl2) {
                        ctrl2->GetProcessId(&pid);
                        ctrl2->Release();
                    }
                    if (SUCCEEDED(ctrl->QueryInterface(__uuidof(ISimpleAudioVolume), reinterpret_cast<void**>(&svol))) && svol) {
                        float vol = 1.0f;
                        BOOL muted = FALSE;
                        svol->GetMasterVolume(&vol);
                        svol->GetMute(&muted);

                        SessionEntry entry;
                        entry.pid = pid;
                        entry.name = get_process_name_by_pid(pid);
                        entry.volume = vol;
                        entry.muted = (muted != FALSE);
                        entry.simple_vol = svol;

                        size_t idx = st->sessions.size();
                        st->sessions.push_back(entry);
                        lv_add_row(st->lv_sessions, {
                            entry.name,
                            std::to_wstring(entry.pid),
                            std::to_wstring(static_cast<int>(std::lround(vol * 100.0f))) + L"%",
                            entry.muted ? L"Muted" : L"Active"
                        }, static_cast<LPARAM>(idx));
                    }
                    ctrl->Release();
                }
                s_enum->Release();
            }
            mgr->Release();
        }
        device->Release();
    }
    enumerator->Release();
}

void sync_selected_app_controls(SoundState* st) {
    int sel = ListView_GetNextItem(st->lv_sessions, -1, LVNI_SELECTED);
    if (sel < 0 || static_cast<size_t>(sel) >= st->sessions.size()) return;
    const auto& s = st->sessions[static_cast<size_t>(sel)];
    SendMessageW(st->app_slider, TBM_SETPOS, TRUE, static_cast<LPARAM>(std::lround(s.volume * 100.0f)));
    SendMessageW(st->app_mute, BM_SETCHECK, s.muted ? BST_CHECKED : BST_UNCHECKED, 0);
}

LRESULT CALLBACK sound_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<SoundState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<SoundState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            st->lbl_device = CreateWindowExW(0, L"STATIC", L"Default Output: Loading...",
                WS_CHILD | WS_VISIBLE, 14, 12, 620, 22, hwnd, reinterpret_cast<HMENU>(ID_LBL_DEVICE), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Master Volume:", WS_CHILD | WS_VISIBLE, 14, 42, 100, 22, hwnd, nullptr, st->hInst, nullptr);
            st->master_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS, 118, 38, 360, 30,
                hwnd, reinterpret_cast<HMENU>(ID_MASTER_SLIDER), st->hInst, nullptr);
            SendMessageW(st->master_slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->master_slider, TBM_SETTICFREQ, 10, 0);

            st->master_label = CreateWindowExW(0, L"STATIC", L"100%", WS_CHILD | WS_VISIBLE, 486, 42, 48, 22,
                hwnd, reinterpret_cast<HMENU>(ID_MASTER_LABEL), st->hInst, nullptr);
            st->master_mute = CreateWindowExW(0, L"BUTTON", L"Mute Master", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                540, 40, 105, 24, hwnd, reinterpret_cast<HMENU>(ID_MASTER_MUTE), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Active Application Audio Sessions (WASAPI):",
                WS_CHILD | WS_VISIBLE, 14, 78, 420, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv_sessions = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 100, 632, 230, hwnd, reinterpret_cast<HMENU>(ID_LV_SESSIONS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_sessions, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_sessions, 0, L"Application", 290);
            lv_add_column(st->lv_sessions, 1, L"PID", 80);
            lv_add_column(st->lv_sessions, 2, L"Volume", 100);
            lv_add_column(st->lv_sessions, 3, L"State", 130);

            CreateWindowExW(0, L"STATIC", L"Selected App:", WS_CHILD | WS_VISIBLE, 14, 344, 100, 22, hwnd, nullptr, st->hInst, nullptr);
            st->app_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS, 118, 340, 360, 30,
                hwnd, reinterpret_cast<HMENU>(ID_APP_SLIDER), st->hInst, nullptr);
            SendMessageW(st->app_slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->app_slider, TBM_SETTICFREQ, 10, 0);

            st->app_mute = CreateWindowExW(0, L"BUTTON", L"Mute App", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                492, 342, 110, 24, hwnd, reinterpret_cast<HMENU>(ID_APP_MUTE), st->hInst, nullptr);

            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh Sessions",       WS_CHILD | WS_VISIBLE, 14, 386, 130, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_REFRESH), st->hInst, nullptr);
            HWND b_mm  = CreateWindowExW(0, L"BUTTON", L"Sound Devices (mmsys.cpl)", WS_CHILD | WS_VISIBLE, 156, 386, 185, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_MMSYS), st->hInst, nullptr);
            HWND b_sv  = CreateWindowExW(0, L"BUTTON", L"Classic SndVol",         WS_CHILD | WS_VISIBLE, 353, 386, 125, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_SNDVOL), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->master_slider, L"Drag to adjust the master speaker/headphone volume for your default output device.");
            add_tooltip(tip, hwnd, st->master_mute,   L"Mute or unmute all system audio.");
            add_tooltip(tip, hwnd, st->app_slider,    L"Click any app in the list above, then drag this slider to change only that app's volume.");
            add_tooltip(tip, hwnd, st->app_mute,      L"Mute or unmute just the selected application.");
            add_tooltip(tip, hwnd, b_ref, L"Reload active audio-playing applications.");
            add_tooltip(tip, hwnd, b_mm,  L"Open classic Sound Control Panel (mmsys.cpl) to switch default playback/recording devices.");
            add_tooltip(tip, hwnd, b_sv,  L"Open the classic Windows Volume Mixer (sndvol.exe).");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->lbl_device, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            reload_wasapi(st);
            return 0;
        }

        case WM_HSCROLL: {
            HWND src = reinterpret_cast<HWND>(lp);
            if (src == st->master_slider && st->ep_vol) {
                int pos = static_cast<int>(SendMessageW(st->master_slider, TBM_GETPOS, 0, 0));
                st->ep_vol->SetMasterVolumeLevelScalar(pos / 100.0f, nullptr);
                SetWindowTextW(st->master_label, (std::to_wstring(pos) + L"%").c_str());
            } else if (src == st->app_slider) {
                int sel = ListView_GetNextItem(st->lv_sessions, -1, LVNI_SELECTED);
                if (sel >= 0 && static_cast<size_t>(sel) < st->sessions.size()) {
                    int pos = static_cast<int>(SendMessageW(st->app_slider, TBM_GETPOS, 0, 0));
                    auto& s = st->sessions[static_cast<size_t>(sel)];
                    s.volume = pos / 100.0f;
                    if (s.simple_vol) s.simple_vol->SetMasterVolume(s.volume, nullptr);
                    std::wstring pct = std::to_wstring(pos) + L"%";
                    ListView_SetItemText(st->lv_sessions, sel, 2, const_cast<wchar_t*>(pct.c_str()));
                }
            }
            return 0;
        }

        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_LV_SESSIONS && nm->code == LVN_ITEMCHANGED) {
                sync_selected_app_controls(st);
            }
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_MASTER_MUTE:
                    if (st->ep_vol) {
                        BOOL m = (SendMessageW(st->master_mute, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        st->ep_vol->SetMute(m, nullptr);
                    }
                    break;
                case ID_APP_MUTE: {
                    int sel = ListView_GetNextItem(st->lv_sessions, -1, LVNI_SELECTED);
                    if (sel >= 0 && static_cast<size_t>(sel) < st->sessions.size()) {
                        BOOL m = (SendMessageW(st->app_mute, BM_GETCHECK, 0, 0) == BST_CHECKED);
                        auto& s = st->sessions[static_cast<size_t>(sel)];
                        s.muted = (m != FALSE);
                        if (s.simple_vol) s.simple_vol->SetMute(m, nullptr);
                        ListView_SetItemText(st->lv_sessions, sel, 3,
                                             const_cast<wchar_t*>(s.muted ? L"Muted" : L"Active"));
                    }
                    break;
                }
                case ID_BTN_REFRESH: reload_wasapi(st); break;
                case ID_BTN_MMSYS:   launch_shell_command(L"control.exe mmsys.cpl"); break;
                case ID_BTN_SNDVOL:  launch_shell_command(L"sndvol.exe"); break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_applet_sound(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = sound_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_SoundApplet";
    RegisterClassExW(&wc);

    SoundState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Sound & Per-App Volume Mixer (WASAPI)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 676, 464, nullptr, nullptr, hInst, &st);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
