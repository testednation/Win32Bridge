#ifdef _WIN32

#include "w32b/applets.h"
#include "w32b/win32_ui.h"

#include <windows.h>
#include <wbemidl.h>
#include <string>

namespace w32b {

namespace {

enum DefCtrl {
    ID_DEF_STATUS_BOX = 8001,
    ID_DEF_LOG = 8002,
    ID_DEF_REFRESH = 8003,
    ID_DEF_QUICK = 8004,
    ID_DEF_FULL = 8005,
    ID_DEF_SIG = 8006,
    ID_DEF_FW = 8007,
};

constexpr UINT WM_DEF_LOG_DONE = WM_APP + 51;

struct DefState {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HWND status_box = nullptr;
    HWND log_box = nullptr;
    bool busy = false;
    std::wstring pending_cmd;
    std::wstring result_text;
};

std::wstring find_mpcmdrun() {
    wchar_t pf64[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ProgramW6432", pf64, MAX_PATH) > 0) {
        std::wstring p = std::wstring(pf64) + L"\\Windows Defender\\MpCmdRun.exe";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    wchar_t pf[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH) > 0) {
        std::wstring p = std::wstring(pf) + L"\\Windows Defender\\MpCmdRun.exe";
        if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) return p;
    }
    wchar_t pd[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"ProgramData", pd, MAX_PATH) > 0) {
        std::wstring base = std::wstring(pd) + L"\\Microsoft\\Windows Defender\\Platform\\";
        WIN32_FIND_DATAW fd = {};
        HANDLE hf = FindFirstFileW((base + L"*").c_str(), &fd);
        std::wstring best;
        if (hf != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') {
                    std::wstring cand = base + fd.cFileName + L"\\MpCmdRun.exe";
                    if (GetFileAttributesW(cand.c_str()) != INVALID_FILE_ATTRIBUTES) {
                        if (cand > best) best = cand;
                    }
                }
            } while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
        if (!best.empty()) return best;
    }
    return {};
}

std::wstring query_defender_wmi() {
    std::wstring out;
    IWbemLocator* loc = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWbemLocator, reinterpret_cast<void**>(&loc))) || !loc) {
        return L"WMI IWbemLocator unavailable.";
    }

    IWbemServices* svc = nullptr;
    BSTR ns = SysAllocString(L"ROOT\\Microsoft\\Windows\\Defender");
    HRESULT hr = loc->ConnectServer(ns, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &svc);
    SysFreeString(ns);

    if (SUCCEEDED(hr) && svc) {
        CoSetProxyBlanket(svc, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                          RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        IEnumWbemClassObject* en = nullptr;
        BSTR lang = SysAllocString(L"WQL");
        BSTR q = SysAllocString(L"SELECT * FROM MSFT_MpComputerStatus");
        if (SUCCEEDED(svc->ExecQuery(lang, q, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &en)) && en) {
            IWbemClassObject* obj = nullptr;
            ULONG ret = 0;
            if (SUCCEEDED(en->Next(WBEM_INFINITE, 1, &obj, &ret)) && ret == 1 && obj) {
                auto get_prop = [&](const wchar_t* name) -> std::wstring {
                    VARIANT v;
                    VariantInit(&v);
                    std::wstring s = L"N/A";
                    if (SUCCEEDED(obj->Get(name, 0, &v, nullptr, nullptr))) {
                        if (v.vt == VT_BOOL) s = (v.boolVal == VARIANT_TRUE) ? L"Enabled" : L"Disabled";
                        else if (v.vt == VT_BSTR && v.bstrVal) s = v.bstrVal;
                        else if (v.vt == VT_I4) s = std::to_wstring(v.lVal);
                        else if (v.vt == VT_UI4) s = std::to_wstring(v.ulVal);
                    }
                    VariantClear(&v);
                    return s;
                };
                out += L"Antivirus Enabled:      " + get_prop(L"AntivirusEnabled") + L"\r\n";
                out += L"Real-Time Protection:   " + get_prop(L"RealTimeProtectionEnabled") + L"\r\n";
                out += L"Behavior Monitor:       " + get_prop(L"BehaviorMonitorEnabled") + L"\r\n";
                out += L"Engine Version:         " + get_prop(L"AMEngineVersion") + L"\r\n";
                out += L"Signature Version:      " + get_prop(L"AntivirusSignatureVersion") + L"\r\n";
                out += L"Quick Scan Age (days):  " + get_prop(L"QuickScanAge") + L"\r\n";
                obj->Release();
            }
            en->Release();
        }
        SysFreeString(lang);
        SysFreeString(q);
        svc->Release();
    } else {
        out = L"Windows Defender WMI namespace unavailable (Defender disabled or 3rd-party AV active).";
    }
    loc->Release();
    return out;
}

DWORD WINAPI defender_worker_thread(LPVOID param) {
    auto* st = reinterpret_cast<DefState*>(param);
    std::string cap;
    bool ok = run_hidden_command_capture(st->pending_cmd, cap, 300000);
    st->result_text = ok ? utf8_to_wide(cap) : L"Failed to execute MpCmdRun.exe.";
    PostMessageW(st->hwnd, WM_DEF_LOG_DONE, 0, 0);
    return 0;
}

void run_mpcmd(DefState* st, const std::wstring& args, const wchar_t* banner) {
    if (st->busy) return;
    std::wstring mp = find_mpcmdrun();
    if (mp.empty()) {
        SetWindowTextW(st->log_box, L"MpCmdRun.exe not found in ProgramFiles or ProgramData.");
        return;
    }
    st->busy = true;
    st->pending_cmd = L"\"" + mp + L"\" " + args;
    SetWindowTextW(st->log_box, banner);
    HANDLE th = CreateThread(nullptr, 0, defender_worker_thread, st, 0, nullptr);
    if (th) CloseHandle(th);
}

LRESULT CALLBACK def_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<DefState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
            st = reinterpret_cast<DefState*>(cs->lpCreateParams);
            st->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));

            CreateWindowExW(0, L"STATIC", L"Windows Defender Engine Status (Native WMI):",
                WS_CHILD | WS_VISIBLE, 14, 12, 420, 20, hwnd, nullptr, st->hInst, nullptr);

            st->status_box = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL,
                14, 34, 650, 125, hwnd, reinterpret_cast<HMENU>(ID_DEF_STATUS_BOX), st->hInst, nullptr);

            HWND b_ref = CreateWindowExW(0, L"BUTTON", L"Refresh WMI",      WS_CHILD | WS_VISIBLE, 14, 168, 105, 28, hwnd, reinterpret_cast<HMENU>(ID_DEF_REFRESH), st->hInst, nullptr);
            HWND b_qk  = CreateWindowExW(0, L"BUTTON", L"Quick Scan",       WS_CHILD | WS_VISIBLE, 127, 168, 105, 28, hwnd, reinterpret_cast<HMENU>(ID_DEF_QUICK), st->hInst, nullptr);
            HWND b_fl  = CreateWindowExW(0, L"BUTTON", L"Full Scan",        WS_CHILD | WS_VISIBLE, 240, 168, 100, 28, hwnd, reinterpret_cast<HMENU>(ID_DEF_FULL), st->hInst, nullptr);
            HWND b_sg  = CreateWindowExW(0, L"BUTTON", L"Update Signatures",WS_CHILD | WS_VISIBLE, 348, 168, 140, 28, hwnd, reinterpret_cast<HMENU>(ID_DEF_SIG), st->hInst, nullptr);
            HWND b_fw  = CreateWindowExW(0, L"BUTTON", L"Firewall (wf.msc)",WS_CHILD | WS_VISIBLE, 496, 168, 168, 28, hwnd, reinterpret_cast<HMENU>(ID_DEF_FW), st->hInst, nullptr);

            HWND tip = create_tooltip(st->hInst, hwnd);
            add_tooltip(tip, hwnd, b_ref, L"Re-query Windows Defender status via WMI.");
            add_tooltip(tip, hwnd, b_qk,  L"Run a fast malware scan of common system folders using MpCmdRun.exe.");
            add_tooltip(tip, hwnd, b_fl,  L"Scan all drives thoroughly for malware (may take several minutes).");
            add_tooltip(tip, hwnd, b_sg,  L"Download the latest Windows Defender virus definitions.");
            add_tooltip(tip, hwnd, b_fw,  L"Open Windows Defender Firewall with Advanced Security (wf.msc).");

            CreateWindowExW(0, L"STATIC", L"MpCmdRun Output:",
                WS_CHILD | WS_VISIBLE, 14, 206, 200, 20, hwnd, nullptr, st->hInst, nullptr);
            st->log_box = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"Ready.",
                WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL,
                14, 228, 650, 196, hwnd, reinterpret_cast<HMENU>(ID_DEF_LOG), st->hInst, nullptr);

            apply_font_to_children(hwnd, get_ui_font());
            SendMessageW(st->status_box, WM_SETFONT, reinterpret_cast<WPARAM>(get_mono_font()), TRUE);
            SendMessageW(st->log_box, WM_SETFONT, reinterpret_cast<WPARAM>(get_mono_font()), TRUE);

            SetWindowTextW(st->status_box, query_defender_wmi().c_str());
            return 0;
        }

        case WM_DEF_LOG_DONE:
            st->busy = false;
            SetWindowTextW(st->log_box, st->result_text.c_str());
            SetWindowTextW(st->status_box, query_defender_wmi().c_str());
            return 0;

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case ID_DEF_REFRESH: SetWindowTextW(st->status_box, query_defender_wmi().c_str()); break;
                case ID_DEF_QUICK:   run_mpcmd(st, L"-Scan -ScanType 1", L"Running Quick Scan via MpCmdRun.exe..."); break;
                case ID_DEF_FULL:    run_mpcmd(st, L"-Scan -ScanType 2", L"Running Full Scan via MpCmdRun.exe..."); break;
                case ID_DEF_SIG:     run_mpcmd(st, L"-SignatureUpdate",  L"Updating Defender signatures..."); break;
                case ID_DEF_FW:      launch_shell_command(L"wf.msc"); break;
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int run_app_defender(HINSTANCE hInst, const std::wstring&) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = def_wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = get_app_icon(hInst, false);
    wc.hIconSm = get_app_icon(hInst, true);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"W32B_DefenderApp";
    RegisterClassExW(&wc);

    DefState st;
    st.hInst = hInst;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Win32Bridge — Windows Defender Dashboard (WMI)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 694, 474, nullptr, nullptr, hInst, &st);
    install_pro_chrome(hwnd, hInst,
        L"Windows Defender Security",
        L"Real-time WMI protection status, signature updates & MpCmdRun Quick/Full scans",
        false);
    center_window(hwnd);
    return run_window_loop(hwnd);
}

} // namespace w32b

#endif // _WIN32
