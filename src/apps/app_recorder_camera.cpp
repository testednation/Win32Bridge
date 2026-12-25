#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/config.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace w32b {

namespace {

// ============================================================================
// 1. Pure Win32 WAV Sound Recorder (winmm waveIn, 44.1kHz 16-bit PCM Mono)
//    Replaces UWP ms-soundrecorder: from Windows XP SP3 through Windows 11
// ============================================================================

enum RecCtrl {
    ID_RC_RECORD = 8501,
    ID_RC_STOP = 8502,
    ID_RC_PLAY = 8503,
    ID_RC_SAVE = 8504,
    ID_RC_CLEAR = 8505,
    ID_RC_VU = 8506,
    ID_RC_TIME = 8507,
    ID_RC_STATUS = 8508,
};

constexpr int kNumWaveBufs = 4;
constexpr int kWaveBufSamples = 4410; // 100ms @ 44.1kHz

struct RecState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND btn_rec = nullptr;
    HWND btn_stop = nullptr;
    HWND btn_play = nullptr;
    HWND btn_save = nullptr;
    HWND vu_bar = nullptr;
    HWND lbl_time = nullptr;
    HWND lbl_status = nullptr;

    HWAVEIN hwi = nullptr;
    bool recording = false;
    WAVEHDR hdrs[kNumWaveBufs] = {};
    int16_t bufs[kNumWaveBufs][kWaveBufSamples] = {};
    std::vector<int16_t> samples;
    std::wstring last_saved_wav;
    int last_peak = 0;

    void stop_recording() {
        if (!recording && !hwi) return;
        recording = false;
        if (hwi) {
            waveInReset(hwi);
            for (int i = 0; i < kNumWaveBufs; ++i) {
                waveInUnprepareHeader(hwi, &hdrs[i], sizeof(WAVEHDR));
            }
            waveInClose(hwi);
            hwi = nullptr;
        }
    }
    ~RecState() { stop_recording(); }
};

bool write_pcm_wav_file(const std::wstring& path, const std::vector<int16_t>& pcm) {
    uint32_t data_bytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    uint32_t riff_size = 36 + data_bytes;
    uint16_t fmt_tag = 1;
    uint16_t channels = 1;
    uint32_t sample_rate = 44100;
    uint32_t byte_rate = sample_rate * channels * 2;
    uint16_t block_align = channels * 2;
    uint16_t bits = 16;
    uint32_t fmt_size = 16;

    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    bool ok = true;
    ok = ok && WriteFile(hf, "RIFF", 4, &wr, nullptr);
    ok = ok && WriteFile(hf, &riff_size, 4, &wr, nullptr);
    ok = ok && WriteFile(hf, "WAVEfmt ", 8, &wr, nullptr);
    ok = ok && WriteFile(hf, &fmt_size, 4, &wr, nullptr);
    ok = ok && WriteFile(hf, &fmt_tag, 2, &wr, nullptr);
    ok = ok && WriteFile(hf, &channels, 2, &wr, nullptr);
    ok = ok && WriteFile(hf, &sample_rate, 4, &wr, nullptr);
    ok = ok && WriteFile(hf, &byte_rate, 4, &wr, nullptr);
    ok = ok && WriteFile(hf, &block_align, 2, &wr, nullptr);
    ok = ok && WriteFile(hf, &bits, 2, &wr, nullptr);
    ok = ok && WriteFile(hf, "data", 4, &wr, nullptr);
    ok = ok && WriteFile(hf, &data_bytes, 4, &wr, nullptr);
    if (ok && data_bytes > 0) {
        ok = ok && WriteFile(hf, pcm.data(), data_bytes, &wr, nullptr);
    }
    CloseHandle(hf);
    return ok;
}

void update_rec_ui(RecState* st) {
    double secs = static_cast<double>(st->samples.size()) / 44100.0;
    int m = static_cast<int>(secs) / 60;
    int s = static_cast<int>(secs) % 60;
    int ds = static_cast<int>((secs - static_cast<int>(secs)) * 10.0);
    wchar_t tb[64] = {};
    swprintf(tb, 64, L"%02d:%02d.%d  (44.1 kHz 16-bit PCM WAV)", m, s, ds);
    SetWindowTextW(st->lbl_time, tb);
    SendMessageW(st->vu_bar, PBM_SETPOS, st->recording ? st->last_peak : 0, 0);
    EnableWindow(st->btn_rec, !st->recording);
    EnableWindow(st->btn_stop, st->recording);
    EnableWindow(st->btn_play, !st->recording && !st->samples.empty());
    EnableWindow(st->btn_save, !st->recording && !st->samples.empty());
}

LRESULT CALLBACK rec_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<RecState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<RecState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            st->lbl_time = CreateWindowExW(0, L"STATIC", L"00:00.0  (44.1 kHz 16-bit PCM WAV)",
                WS_CHILD | WS_VISIBLE | SS_CENTER, 14, 14, 444, 28,
                hwnd, reinterpret_cast<HMENU>(ID_RC_TIME), st->hInst, nullptr);

            CreateWindowExW(0, L"STATIC", L"Mic Level:", WS_CHILD | WS_VISIBLE, 14, 52, 70, 18, hwnd, nullptr, st->hInst, nullptr);
            st->vu_bar = CreateWindowExW(0, PROGRESS_CLASSW, L"",
                WS_CHILD | WS_VISIBLE | PBS_SMOOTH, 88, 50, 370, 20,
                hwnd, reinterpret_cast<HMENU>(ID_RC_VU), st->hInst, nullptr);
            SendMessageW(st->vu_bar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));

            st->btn_rec  = CreateWindowExW(0, L"BUTTON", L"Record",     WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 14, 86, 84, 32, hwnd, reinterpret_cast<HMENU>(ID_RC_RECORD), st->hInst, nullptr);
            st->btn_stop = CreateWindowExW(0, L"BUTTON", L"Stop",       WS_CHILD | WS_VISIBLE, 104, 86, 74, 32, hwnd, reinterpret_cast<HMENU>(ID_RC_STOP), st->hInst, nullptr);
            st->btn_play = CreateWindowExW(0, L"BUTTON", L"Play Back",  WS_CHILD | WS_VISIBLE, 184, 86, 90, 32, hwnd, reinterpret_cast<HMENU>(ID_RC_PLAY), st->hInst, nullptr);
            st->btn_save = CreateWindowExW(0, L"BUTTON", L"Save WAV...",WS_CHILD | WS_VISIBLE, 280, 86, 98, 32, hwnd, reinterpret_cast<HMENU>(ID_RC_SAVE), st->hInst, nullptr);
            HWND b_clr   = CreateWindowExW(0, L"BUTTON", L"Clear",      WS_CHILD | WS_VISIBLE, 384, 86, 74, 32, hwnd, reinterpret_cast<HMENU>(ID_RC_CLEAR), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Ready. Click Record to capture audio from your default microphone.",
                WS_CHILD | WS_VISIBLE, 14, 130, 444, 22, hwnd, reinterpret_cast<HMENU>(ID_RC_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, st->btn_rec,  L"Start recording uncompressed 44.1 kHz 16-bit WAV audio from your default microphone.");
            add_tooltip(tip, hwnd, st->btn_stop, L"Stop recording.");
            add_tooltip(tip, hwnd, st->btn_play, L"Play back your recording immediately using Windows audio.");
            add_tooltip(tip, hwnd, st->btn_save, L"Save the recording as a standard .wav file anywhere on your PC.");
            add_tooltip(tip, hwnd, b_clr,        L"Discard the current recording buffer.");

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->lbl_time, WM_SETFONT, reinterpret_cast<WPARAM>(get_ui_bold_font()), TRUE);
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);
            update_rec_ui(st);
            return 0;
        }

        case MM_WIM_DATA: {
            auto* wh = reinterpret_cast<WAVEHDR*>(lp);
            if (wh && wh->dwBytesRecorded > 0 && st->recording) {
                size_t cnt = wh->dwBytesRecorded / sizeof(int16_t);
                const int16_t* data = reinterpret_cast<const int16_t*>(wh->lpData);
                int peak = 0;
                for (size_t i = 0; i < cnt; ++i) {
                    int a = std::abs(static_cast<int>(data[i]));
                    if (a > peak) peak = a;
                }
                st->last_peak = std::min(100, (peak * 100) / 32767);
                st->samples.insert(st->samples.end(), data, data + cnt);
                update_rec_ui(st);
                if (st->hwi && st->recording) {
                    waveInAddBuffer(st->hwi, wh, sizeof(WAVEHDR));
                }
            }
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_RC_RECORD: {
                    if (st->recording) break;
                    WAVEFORMATEX wf = {};
                    wf.wFormatTag = WAVE_FORMAT_PCM;
                    wf.nChannels = 1;
                    wf.nSamplesPerSec = 44100;
                    wf.wBitsPerSample = 16;
                    wf.nBlockAlign = 2;
                    wf.nAvgBytesPerSec = 44100 * 2;
                    MMRESULT rc = waveInOpen(&st->hwi, WAVE_MAPPER, &wf,
                                             reinterpret_cast<DWORD_PTR>(hwnd), 0, CALLBACK_WINDOW);
                    if (rc != MMSYSERR_NOERROR) {
                        SetWindowTextW(st->lbl_status, L"No recording microphone detected or waveInOpen failed.");
                        break;
                    }
                    st->recording = true;
                    for (int i = 0; i < kNumWaveBufs; ++i) {
                        std::memset(&st->hdrs[i], 0, sizeof(WAVEHDR));
                        st->hdrs[i].lpData = reinterpret_cast<LPSTR>(st->bufs[i]);
                        st->hdrs[i].dwBufferLength = sizeof(st->bufs[i]);
                        waveInPrepareHeader(st->hwi, &st->hdrs[i], sizeof(WAVEHDR));
                        waveInAddBuffer(st->hwi, &st->hdrs[i], sizeof(WAVEHDR));
                    }
                    waveInStart(st->hwi);
                    SetWindowTextW(st->lbl_status, L"Recording... Click Stop when finished.");
                    update_rec_ui(st);
                    break;
                }
                case ID_RC_STOP:
                    st->stop_recording();
                    SetWindowTextW(st->lbl_status, L"Recording stopped. Click Play Back or Save WAV.");
                    update_rec_ui(st);
                    break;
                case ID_RC_PLAY: {
                    if (st->samples.empty()) break;
                    std::wstring tmp = get_appdata_dir() + L"\\preview_recording.wav";
                    if (write_pcm_wav_file(tmp, st->samples)) {
                        PlaySoundW(tmp.c_str(), nullptr, SND_FILENAME | SND_ASYNC);
                        SetWindowTextW(st->lbl_status, L"Playing back recorded audio...");
                    }
                    break;
                }
                case ID_RC_SAVE: {
                    if (st->samples.empty()) break;
                    wchar_t file[MAX_PATH] = L"recording.wav";
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"WAV Audio (*.wav)\0*.wav\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.lpstrDefExt = L"wav";
                    ofn.Flags = OFN_OVERWRITEPROMPT;
                    if (GetSaveFileNameW(&ofn)) {
                        bool ok = write_pcm_wav_file(file, st->samples);
                        SetWindowTextW(st->lbl_status, ok ? (L"Saved WAV: " + std::wstring(file)).c_str() : L"Failed to write WAV file.");
                    }
                    break;
                }
                case ID_RC_CLEAR:
                    PlaySoundW(nullptr, nullptr, 0);
                    st->stop_recording();
                    st->samples.clear();
                    st->last_peak = 0;
                    SetWindowTextW(st->lbl_status, L"Recording buffer cleared.");
                    update_rec_ui(st);
                    break;
            }
            return 0;

        case WM_DESTROY:
            PlaySoundW(nullptr, nullptr, 0);
            st->stop_recording();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ============================================================================
// 2. Pure Win32 Webcam Snapshot (Dynamic avicap32.dll — XP SP3 through Win11)
//    Replaces UWP ms-camera: / microsoft.windows.camera:
// ============================================================================

constexpr UINT W32B_WM_CAP_DRIVER_CONNECT    = WM_USER + 10;
constexpr UINT W32B_WM_CAP_DRIVER_DISCONNECT = WM_USER + 11;
constexpr UINT W32B_WM_CAP_FILE_SAVEDIBW     = WM_USER + 125;
constexpr UINT W32B_WM_CAP_DLG_VIDEOFORMAT   = WM_USER + 41;
constexpr UINT W32B_WM_CAP_DLG_VIDEOSOURCE   = WM_USER + 42;
constexpr UINT W32B_WM_CAP_SET_PREVIEW       = WM_USER + 50;
constexpr UINT W32B_WM_CAP_SET_PREVIEWRATE   = WM_USER + 52;
constexpr UINT W32B_WM_CAP_SET_SCALE         = WM_USER + 53;

enum CamCtrl {
    ID_CM_SNAP = 8601,
    ID_CM_SOURCE = 8602,
    ID_CM_FORMAT = 8603,
    ID_CM_RECONNECT = 8604,
    ID_CM_STATUS = 8605,
};

struct CamState {
    HINSTANCE hInst = nullptr;
    HMODULE avicap = nullptr;
    HWND hcap = nullptr;
    HWND lbl_status = nullptr;
    bool connected = false;

    void disconnect() {
        if (hcap && connected) {
            SendMessageW(hcap, W32B_WM_CAP_SET_PREVIEW, FALSE, 0);
            SendMessageW(hcap, W32B_WM_CAP_DRIVER_DISCONNECT, 0, 0);
            connected = false;
        }
    }
    ~CamState() {
        disconnect();
        if (avicap) FreeLibrary(avicap);
    }
};

void connect_camera(CamState* st) {
    if (!st->hcap) return;
    st->disconnect();
    if (SendMessageW(st->hcap, W32B_WM_CAP_DRIVER_CONNECT, 0, 0)) {
        st->connected = true;
        SendMessageW(st->hcap, W32B_WM_CAP_SET_SCALE, TRUE, 0);
        SendMessageW(st->hcap, W32B_WM_CAP_SET_PREVIEWRATE, 33, 0); // ~30 fps
        SendMessageW(st->hcap, W32B_WM_CAP_SET_PREVIEW, TRUE, 0);
        SetWindowTextW(st->lbl_status, L"Webcam connected (30 FPS preview). Click 'Snap Photo (BMP)' to capture.");
    } else {
        SetWindowTextW(st->lbl_status, L"No webcam detected or camera is in use by another app.");
    }
}

LRESULT CALLBACK cam_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<CamState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<CamState*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            HWND b_snap = CreateWindowExW(0, L"BUTTON", L"Snap Photo (BMP)...", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 14, 10, 150, 28, hwnd, reinterpret_cast<HMENU>(ID_CM_SNAP), st->hInst, nullptr);
            HWND b_src  = CreateWindowExW(0, L"BUTTON", L"Camera Source...",    WS_CHILD | WS_VISIBLE, 172, 10, 128, 28, hwnd, reinterpret_cast<HMENU>(ID_CM_SOURCE), st->hInst, nullptr);
            HWND b_fmt  = CreateWindowExW(0, L"BUTTON", L"Video Format...",     WS_CHILD | WS_VISIBLE, 308, 10, 120, 28, hwnd, reinterpret_cast<HMENU>(ID_CM_FORMAT), st->hInst, nullptr);
            HWND b_rec  = CreateWindowExW(0, L"BUTTON", L"Reconnect",           WS_CHILD | WS_VISIBLE, 436, 10, 96, 28, hwnd, reinterpret_cast<HMENU>(ID_CM_RECONNECT), st->hInst, nullptr);

            st->lbl_status = CreateWindowExW(0, L"STATIC", L"Initializing avicap32.dll webcam preview...",
                WS_CHILD | WS_VISIBLE, 14, 456, 624, 22, hwnd, reinterpret_cast<HMENU>(ID_CM_STATUS), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_snap, L"Capture the current webcam frame and save it as a BMP image.");
            add_tooltip(tip, hwnd, b_src,  L"Pick which webcam device to use if you have multiple cameras.");
            add_tooltip(tip, hwnd, b_fmt,  L"Change camera capture resolution and pixel format.");
            add_tooltip(tip, hwnd, b_rec,  L"Reconnect to the default webcam device.");

            apply_font_to_children(hwnd, get_ui_font());
            UserConfig cfg = load_config_file(get_config_path_utf8());
            apply_window_theme(hwnd, cfg.theme_mode);

            st->avicap = LoadLibraryW(L"avicap32.dll");
            if (st->avicap) {
                using CapCreateFn = HWND(WINAPI*)(LPCWSTR, DWORD, int, int, int, int, HWND, int);
                auto fn = reinterpret_cast<CapCreateFn>(GetProcAddress(st->avicap, "capCreateCaptureWindowW"));
                if (fn) {
                    st->hcap = fn(L"W32B_CamPreview", WS_CHILD | WS_VISIBLE | WS_BORDER,
                                  14, 46, 624, 402, hwnd, 8699);
                    connect_camera(st);
                }
            }
            if (!st->hcap) {
                SetWindowTextW(st->lbl_status, L"avicap32.dll video capture subsystem unavailable on this OS.");
            }
            return 0;
        }

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_CM_SNAP: {
                    if (!st->hcap || !st->connected) {
                        SetWindowTextW(st->lbl_status, L"Connect a webcam first before snapping a photo.");
                        break;
                    }
                    wchar_t file[MAX_PATH] = L"webcam_snapshot.bmp";
                    OPENFILENAMEW ofn = {};
                    ofn.lStructSize = sizeof(ofn);
                    ofn.hwndOwner = hwnd;
                    ofn.lpstrFilter = L"Bitmap Image (*.bmp)\0*.bmp\0";
                    ofn.lpstrFile = file;
                    ofn.nMaxFile = MAX_PATH;
                    ofn.lpstrDefExt = L"bmp";
                    ofn.Flags = OFN_OVERWRITEPROMPT;
                    if (GetSaveFileNameW(&ofn)) {
                        BOOL ok = static_cast<BOOL>(SendMessageW(st->hcap, W32B_WM_CAP_FILE_SAVEDIBW, 0, reinterpret_cast<LPARAM>(file)));
                        SetWindowTextW(st->lbl_status, ok ? (L"Saved snapshot: " + std::wstring(file)).c_str() : L"Snapshot capture failed.");
                    }
                    break;
                }
                case ID_CM_SOURCE:
                    if (st->hcap && st->connected) SendMessageW(st->hcap, W32B_WM_CAP_DLG_VIDEOSOURCE, 0, 0);
                    break;
                case ID_CM_FORMAT:
                    if (st->hcap && st->connected) SendMessageW(st->hcap, W32B_WM_CAP_DLG_VIDEOFORMAT, 0, 0);
                    break;
                case ID_CM_RECONNECT:
                    connect_camera(st);
                    break;
            }
            return 0;

        case WM_DESTROY:
            st->disconnect();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_app_recorder(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = rec_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_RecorderApp";
    RegisterClassExW(&wc);

    RecState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Sound Recorder (WAV)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 488, 198, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Sound Recorder (WAV)",
        L"44.1 kHz 16-bit PCM microphone recording with live VU meter & instant playback",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

int run_app_camera(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = cam_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_CameraApp";
    RegisterClassExW(&wc);

    CamState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Webcam Snapshot (avicap32)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 668, 524, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Webcam Snapshot",
        L"Live 30 FPS avicap32 camera preview & instant BMP photo capture",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
