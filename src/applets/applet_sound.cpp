#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <psapi.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace w32b {

namespace {

// Minimal IPolicyConfig COM interface to switch Default Playback Device cleanly without launching mmsys.cpl
struct W32B_IPolicyConfig : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(PCWSTR, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(PCWSTR, INT, void**) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(PCWSTR) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(PCWSTR, void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(PCWSTR, INT, void*, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(PCWSTR, void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(PCWSTR wszDeviceId, ERole eRole) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(PCWSTR, INT) = 0;
};

static const CLSID kClsidPolicyConfig = {
    0x870af99c, 0x171d, 0x4f9e, {0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9}
};
static const IID kIidPolicyConfig = {
    0xf8679f50, 0x850a, 0x41cf, {0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8}
};

// Self-contained IAudioMeterInformation (MinGW endpointvolume.h only forward-declares it)
struct W32B_IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float* pfPeak) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT* pnChannelCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32 u32ChannelCount, float* afPeakValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* pdwHardwareSupportMask) = 0;
};
static const IID kIidAudioMeterInfo = {
    0xc02216f6, 0x8c67, 0x4b5b, {0x9d, 0x00, 0xd0, 0x08, 0xe7, 0x3e, 0x00, 0x64}
};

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
    ID_CB_DEVICES = 2010,
    ID_BTN_SET_DEV = 2011,
    ID_VU_BAR = 2012,
};

struct OutputDeviceEntry {
    std::wstring id;
    std::wstring name;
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
    HWND cb_devices = nullptr;
    HWND master_slider = nullptr;
    HWND master_mute = nullptr;
    HWND master_label = nullptr;
    HWND vu_bar = nullptr;
    HWND lv_sessions = nullptr;
    HWND app_slider = nullptr;
    HWND app_mute = nullptr;

    IAudioEndpointVolume* ep_vol = nullptr;
    W32B_IAudioMeterInformation* ep_meter = nullptr;
    std::vector<OutputDeviceEntry> devices;
    std::vector<SessionEntry> sessions;

    void release_com() {
        for (auto& s : sessions) {
            if (s.simple_vol) s.simple_vol->Release();
        }
        sessions.clear();
        if (ep_meter) {
            ep_meter->Release();
            ep_meter = nullptr;
        }
        if (ep_vol) {
            ep_vol->Release();
            ep_vol = nullptr;
        }
    }
    ~SoundState() { release_com(); }
};

std::wstring get_process_name_by_pid(DWORD pid) {
    if (pid == 0) return L"System Sounds";
    using QueryFullNameFn = BOOL(WINAPI*)(HANDLE, DWORD, LPWSTR, PDWORD);
    static QueryFullNameFn pQueryFull = reinterpret_cast<QueryFullNameFn>(
        GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "QueryFullProcessImageNameW"));
    HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) hp = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!hp) return L"PID " + std::to_wstring(pid);
    wchar_t path[MAX_PATH] = {};
    DWORD sz = MAX_PATH;
    std::wstring name = L"PID " + std::to_wstring(pid);
    if (pQueryFull && pQueryFull(hp, 0, path, &sz)) {
        std::wstring full(path, sz);
        size_t pos = full.find_last_of(L"\\/");
        name = (pos != std::wstring::npos) ? full.substr(pos + 1) : full;
    }
    CloseHandle(hp);
    return name;
}

std::wstring read_device_friendly_name(IMMDevice* dev) {
    std::wstring dev_name = L"Audio Output Device";
    IPropertyStore* props = nullptr;
    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props)) && props) {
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
    return dev_name;
}

bool set_default_playback_device(const std::wstring& device_id) {
    if (device_id.empty()) return false;
    W32B_IPolicyConfig* pcfg = nullptr;
    HRESULT hr = CoCreateInstance(kClsidPolicyConfig, nullptr, CLSCTX_ALL,
                                  kIidPolicyConfig, reinterpret_cast<void**>(&pcfg));
    if (FAILED(hr) || !pcfg) return false;
    hr = pcfg->SetDefaultEndpoint(device_id.c_str(), eConsole);
    pcfg->SetDefaultEndpoint(device_id.c_str(), eMultimedia);
    pcfg->SetDefaultEndpoint(device_id.c_str(), eCommunications);
    pcfg->Release();
    return SUCCEEDED(hr);
}

void reload_wasapi(SoundState* st) {
    st->release_com();
    ListView_DeleteAllItems(st->lv_sessions);
    SendMessageW(st->cb_devices, CB_RESETCONTENT, 0, 0);
    st->devices.clear();

    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                  __uuidof(IMMDeviceEnumerator), reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr) || !enumerator) {
        SendMessageW(st->cb_devices, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"(WASAPI unavailable on this OS)"));
        SendMessageW(st->cb_devices, CB_SETCURSEL, 0, 0);
        return;
    }

    std::wstring default_id;
    IMMDevice* device = nullptr;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    if (SUCCEEDED(hr) && device) {
        LPWSTR wid = nullptr;
        if (SUCCEEDED(device->GetId(&wid)) && wid) {
            default_id = wid;
            CoTaskMemFree(wid);
        }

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

        device->Activate(kIidAudioMeterInfo, CLSCTX_ALL, nullptr,
                         reinterpret_cast<void**>(&st->ep_meter));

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

    // Enumerate all active playback endpoints for 1-click output device switching
    IMMDeviceCollection* coll = nullptr;
    int active_dev_idx = 0;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &coll)) && coll) {
        UINT n = 0;
        coll->GetCount(&n);
        for (UINT i = 0; i < n; ++i) {
            IMMDevice* d = nullptr;
            if (SUCCEEDED(coll->Item(i, &d)) && d) {
                LPWSTR wid = nullptr;
                OutputDeviceEntry ode;
                if (SUCCEEDED(d->GetId(&wid)) && wid) {
                    ode.id = wid;
                    CoTaskMemFree(wid);
                }
                ode.name = read_device_friendly_name(d);
                if (ode.id == default_id) active_dev_idx = static_cast<int>(st->devices.size());
                st->devices.push_back(ode);
                SendMessageW(st->cb_devices, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ode.name.c_str()));
                d->Release();
            }
        }
        coll->Release();
    }
    if (!st->devices.empty()) {
        SendMessageW(st->cb_devices, CB_SETCURSEL, active_dev_idx, 0);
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

            CreateWindowExW(0, L"STATIC", L"Playback Device:", WS_CHILD | WS_VISIBLE, 14, 15, 102, 20, hwnd, nullptr, st->hInst, nullptr);
            st->cb_devices = CreateWindowExW(0, WC_COMBOBOXW, L"",
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                118, 11, 396, 200, hwnd, reinterpret_cast<HMENU>(ID_CB_DEVICES), st->hInst, nullptr);
            HWND b_setdev = CreateWindowExW(0, L"BUTTON", L"Set Default", WS_CHILD | WS_VISIBLE,
                522, 10, 124, 26, hwnd, reinterpret_cast<HMENU>(ID_BTN_SET_DEV), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Master Volume:", WS_CHILD | WS_VISIBLE, 14, 48, 100, 22, hwnd, nullptr, st->hInst, nullptr);
            st->master_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS, 118, 44, 360, 30,
                hwnd, reinterpret_cast<HMENU>(ID_MASTER_SLIDER), st->hInst, nullptr);
            SendMessageW(st->master_slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->master_slider, TBM_SETTICFREQ, 10, 0);

            st->master_label = CreateWindowExW(0, L"STATIC", L"100%", WS_CHILD | WS_VISIBLE, 486, 48, 48, 22,
                hwnd, reinterpret_cast<HMENU>(ID_MASTER_LABEL), st->hInst, nullptr);
            st->master_mute = CreateWindowExW(0, L"BUTTON", L"Mute Master", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                540, 46, 105, 24, hwnd, reinterpret_cast<HMENU>(ID_MASTER_MUTE), st->hInst, nullptr);

            // Live VU Peak Meter
            CreateWindowExW(0, L"STATIC", L"Live Output VU:", WS_CHILD | WS_VISIBLE, 14, 80, 100, 18, hwnd, nullptr, st->hInst, nullptr);
            st->vu_bar = CreateWindowExW(0, PROGRESS_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 118, 80, 528, 16,
                hwnd, reinterpret_cast<HMENU>(ID_VU_BAR), st->hInst, nullptr);
            SendMessageW(st->vu_bar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

            CreateWindowExW(0, L"STATIC", L"Active Application Audio Sessions (WASAPI):",
                WS_CHILD | WS_VISIBLE, 14, 106, 420, 20, hwnd, nullptr, st->hInst, nullptr);

            st->lv_sessions = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                14, 128, 632, 212, hwnd, reinterpret_cast<HMENU>(ID_LV_SESSIONS), st->hInst, nullptr);
            ListView_SetExtendedListViewStyle(st->lv_sessions, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
            lv_add_column(st->lv_sessions, 0, L"Application", 290);
            lv_add_column(st->lv_sessions, 1, L"PID", 80);
            lv_add_column(st->lv_sessions, 2, L"Volume", 100);
            lv_add_column(st->lv_sessions, 3, L"State", 130);

            CreateWindowExW(0, L"STATIC", L"Selected App:", WS_CHILD | WS_VISIBLE, 14, 354, 100, 22, hwnd, nullptr, st->hInst, nullptr);
            st->app_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_AUTOTICKS, 118, 350, 360, 30,
                hwnd, reinterpret_cast<HMENU>(ID_APP_SLIDER), st->hInst, nullptr);
            SendMessageW(st->app_slider, TBM_SETRANGE, TRUE, MAKELONG(0, 100));
            SendMessageW(st->app_slider, TBM_SETTICFREQ, 10, 0);

            st->app_mute = CreateWindowExW(0, L"BUTTON", L"Mute App", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                492, 352, 110, 24, hwnd, reinterpret_cast<HMENU>(ID_APP_MUTE), st->hInst, nullptr);

            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh Sessions",       WS_CHILD | WS_VISIBLE, 14, 396, 130, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_REFRESH), st->hInst, nullptr);
            HWND b_mm  = CreateWindowExW(0, L"BUTTON", L"Sound Devices (mmsys.cpl)", WS_CHILD | WS_VISIBLE, 156, 396, 185, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_MMSYS), st->hInst, nullptr);
            HWND b_sv  = CreateWindowExW(0, L"BUTTON", L"Classic SndVol",         WS_CHILD | WS_VISIBLE, 353, 396, 125, 28, hwnd, reinterpret_cast<HMENU>(ID_BTN_SNDVOL), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->cb_devices,    L"Select any connected speaker, headphone, HDMI, or USB audio output.");
            add_tooltip(tip, hwnd, b_setdev,          L"Switch the Windows default playback device immediately.");
            add_tooltip(tip, hwnd, st->master_slider, L"Drag to adjust the master speaker/headphone volume for your default output device.");
            add_tooltip(tip, hwnd, st->master_mute,   L"Mute or unmute all system audio.");
            add_tooltip(tip, hwnd, st->vu_bar,        L"Real-time master audio peak level meter (WASAPI IAudioMeterInformation).");
            add_tooltip(tip, hwnd, st->app_slider,    L"Click any app in the list above, then drag this slider to change only that app's volume.");
            add_tooltip(tip, hwnd, st->app_mute,      L"Mute or unmute just the selected application.");
            add_tooltip(tip, hwnd, b_ref, L"Reload active audio devices and audio-playing applications.");
            add_tooltip(tip, hwnd, b_mm,  L"Open classic Sound Control Panel (mmsys.cpl) for advanced speaker/microphone setup.");
            add_tooltip(tip, hwnd, b_sv,  L"Open the classic Windows Volume Mixer (sndvol.exe).");

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            reload_wasapi(st);
            SetTimer(hwnd, 1, 60, nullptr);
            return 0;
        }

        case WM_TIMER: {
            if (st->ep_meter) {
                float peak = 0.0f;
                if (SUCCEEDED(st->ep_meter->GetPeakValue(&peak))) {
                    int pct = std::max(0, std::min(100, static_cast<int>(std::lround(peak * 100.0f))));
                    SendMessageW(st->vu_bar, PBM_SETPOS, pct, 0);
                }
            }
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
                case ID_BTN_SET_DEV: {
                    int sel = static_cast<int>(SendMessageW(st->cb_devices, CB_GETCURSEL, 0, 0));
                    if (sel >= 0 && static_cast<size_t>(sel) < st->devices.size()) {
                        set_default_playback_device(st->devices[static_cast<size_t>(sel)].id);
                        reload_wasapi(st);
                    }
                    break;
                }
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
            KillTimer(hwnd, 1);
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
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_SoundApplet";
    RegisterClassExW(&wc);

    SoundState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Sound, VU Meter & Device Switcher (WASAPI)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 676, 474, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Sound, VU Meter & Per-App Mixer",
        L"Switch default playback devices, monitor live WASAPI peaks & control per-app volumes",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
