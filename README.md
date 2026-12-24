# Win32Bridge (v2.0.0)

**Win32Bridge** is a zero-dependency C/C++17 native Win32 replacement suite for Windows XP SP3 through Windows 11 `ms-*://` URI protocols — replacing `SystemSettings.exe`, `ShellExperienceHost.exe`, WebView2 flyouts, and inbox UWP/Store apps with **26 fast, lightweight native Win32 tools**, classic Explorer tweaks, and a **Multi-Shell Companion Bridge**.

![Win32Bridge v2.0.0 Classic Win32 Control Center](docs/screenshot-hub.png)

## What's New in v2.0.0 (Massive Release!)

![Win32Bridge v2.0.0 Multi-Shell Companion Bridge](docs/screenshot-shells.png)

1. **Multi-Shell Companion Bridge — Works with ANY Shell (`--applet shells` / `msdispatch.exe --shells`)**:
   * Auto-detects **9 popular alternative Windows shells** — **Open-Shell**, **ExplorerPatcher**, **StartAllBack**, **Start11**, **RetroBar**, **Windhawk**, **Cairo Desktop**, **bbLean / Blackbox for Windows**, and **LiteStep** — **plus ANY custom shell `.exe`** you browse to!
   * Set your preferred companion shell, launch its settings/executable, configure a per-user `HKCU\...\Winlogon\Shell` login replacement (with **1-click Reset to `explorer.exe`**), and apply the **Classic Desktop Profile** safety guard (verifies an alternative shell is installed before letting you disable UWP `StartMenuExperienceHost` & `ShellExperienceHost`).
2. **Classic Explorer & Win10/11 Tweaks (`--applet tweaks` / `msdispatch.exe --tweaks`)**:
   * 1-click reversible registry tweaks: Restore Classic Win11 Right-Click Context Menu, Always Show File Extensions, Show Hidden Files, Disable Lock Screen, Disable Windows Recall AI, Disable Bing Start Search, Show Taskbar Clock Seconds, and Disable Aero Shake — plus 1-click **Restart Explorer** and **Reset All to Windows Defaults**.
3. **Win32 Clipboard History (`--applet clipboard` / `Ctrl+Alt+V`)**:
   * Replaces the UWP `Win+V` panel with a fast searchable, pinnable Win32 clipboard history popup backed by dynamic `AddClipboardFormatListener` (with `SetClipboardViewer` fallback on WinXP SP3) and instant `SendInput(Ctrl+V)` pasting into your previous window.
4. **Virtual Desktop & Window Switcher (`--applet desktops` / `Ctrl+Alt+T`)**:
   * Replaces the heavy UWP Task View (`ms-taskswitcher:`) with an instant searchable Win32 window & `IVirtualDesktopManager` switcher + Previous / Next / New Virtual Desktop controls.
5. **ScreenClip GDI Annotation Editor (`--applet flyout-clip` / `Ctrl+Alt+S`)**:
   * Captures any screen region to clipboard and opens a native Win32 GDI **Annotator** with **Red Pen**, **Yellow Highlighter**, **Pointer Arrow**, **Rectangle**, **Black Redact Box**, **Undo (`Ctrl+Z`)**, **Copy**, and **Save PNG (WIC) / BMP (GDI)**. Hold `Ctrl` while dragging for silent copy-only, or `Shift` for instant Save PNG.
6. **Classic Notification Center & Log (`--applet flyout-controls` / `Ctrl+Alt+A`)**:
   * Upgraded Quick Controls popup with a persistent **Recent Notifications** log, `Test Toast` / `Clear Log` buttons, and quick launchers for Clipboard History & Virtual Desktops.
7. **Display HDR Toggle & Per-Monitor DPI Scaling (`--applet display`)**:
   * Dynamic `QueryDisplayConfig` / `DisplayConfigSetDeviceInfo` controls to toggle **HDR (Advanced Color)** and change **Per-Monitor DPI Scaling (100%–500%)** right next to Resolution, Refresh Rate, and Night Light warmth.
8. **Sound Live VU Peak Meter & 1-Click Playback Device Switcher (`--applet sound`)**:
   * Live 60ms WASAPI `IAudioMeterInformation` VU peak meter + 1-click Playback Device dropdown (`IPolicyConfig` COM) alongside per-app volume sliders.
9. **Fast NTFS MFT Search (`--applet search` / `search-ms:`)**:
   * Optional Administrator **NTFS MFT USN Journal** (`FSCTL_ENUM_USN_DATA`) drive-wide scan with automatic fallback to `FindFirstFileExW`, while continuing to block remote UNC/SMB phishing vectors.
10. **Default Apps & File Associations Manager (`--applet defaultapps` / `ms-settings:defaultapps`)**:
    * Inspects `.pdf`, `.png`, `.jpg`, `.mp4`, `.mp3`, `.txt`, `.html`, `.zip`, `http`, `https`, `mailto` (plus any custom extension) via `AssocQueryStringW`, assigns any Win32 `.exe` directly, and exports text backups.
11. **Native WAV Sound Recorder (`--applet recorder` / `ms-soundrecorder:`) & Webcam Snapshot (`--applet camera` / `ms-camera:`)**:
    * Pure Win32 `winmm` 44.1 kHz 16-bit PCM WAV microphone recorder with live VU bar & playback, plus dynamic `avicap32.dll` 30 FPS live webcam preview & BMP photo capture — working from **WinXP SP3 through Win11**.
12. **Custom Route Override Editor (Tab 2 in Hub)**:
    * Double-click or click **Edit Override...** on any of the 175+ `ms-*` routes to point it to any custom `.exe`, `applet:<id>`, or `block`, saved directly to `win32bridge.ini`.
13. **Dark Titlebar / Light / Auto / Classic Win95-2000 3D Theme Engine**:
    * Switch themes live in Tab 3 (uses dynamic `dwmapi.dll` immersive dark mode on Win10/11 and `uxtheme.dll` clear for crisp Classic 3D controls).
14. **Portable `.w32b` Profile Export / Import**:
    * Export all routes, custom overrides, preferred shell, theme, and Explorer tweaks into a single `.w32b` file and restore them on any PC in 1 click.
15. **Windows XP SP3 32-bit Target (`Win32Bridge-v2.0.0-win32-xp-portable.zip`)**:
    * Compiled with subsystem `5.01` and **audited to contain ZERO Vista+ static API imports** (`GetTickCount64`, `RegDeleteTreeW`, `InetNtopA`, `QueryFullProcessImageNameW`, `AddClipboardFormatListener`, `QueryDisplayConfig`, `SetSuspendState` are all dynamically resolved or replaced with pure C/XP fallbacks).

---

## UWP Component Manager (`--applet uwp`)

![Win32Bridge UWP Component Manager](docs/screenshot-uwp.png)

* Catalogs **42 Windows 8–11 UWP SystemApps, Inbox Store packages, and UWP background services** grouped into 3 beginner safety tiers (`Safe (Bloat)`, `Win32Bridge Replaced`, `Advanced (Shell)`).
* **Disable (IFEO + Services + Policies)**, **Rename (`.w32b_disabled`)**, **Remove (Appx Purge)**, and **1-Click Restore All** via `%APPDATA%\Win32Bridge\uwp_undo.manifest`.

---

## Global Hotkeys (When Tray Companion Is Running)

| Hotkey | Action |
|---|---|
| `Ctrl+Alt+A` | Quick Controls & Notification Log |
| `Ctrl+Alt+N` | Available Wi-Fi Networks Flyout |
| `Ctrl+Alt+V` | Clipboard History (Search / Pin / Paste) |
| `Ctrl+Alt+T` | Virtual Desktops & Window Switcher |
| `Ctrl+Alt+S` | ScreenClip & GDI Annotation Editor |
| `Ctrl+Alt+P` | Display Projection (1–4) |
| `Ctrl+Alt+E` | Emoji & Unicode Symbol Picker |
| `Ctrl+Alt+W` | Open Win32Bridge Control Center Hub |

---

## Downloads & Architecture

* **Zero external runtime dependencies**: Statically linked C++17 Win32 binaries importing **only** stock Windows system DLLs (no UWP, no WinUI/XAML, no WebView2, no .NET, no MinGW/VC++ redistributables).
* **Installers & Portable Builds**:
  * `Win32Bridge-v2.0.0-Setup.exe` — Unified Inno Setup 6 Installer (auto-selects native x64 on 64-bit Windows, x86 on 32-bit Windows).
  * `Win32Bridge-v2.0.0-win32-Setup.exe` — Standalone 32-bit Installer (WOW64-safe on 64-bit Windows and native on 32-bit Windows).
  * `Win32Bridge-v2.0.0-win64-portable.zip` / `win32-portable.zip` / `win32-xp-portable.zip` (MinGW-w64) + MSVC x64 & x86 portable ZIPs + `SHA256SUMS.txt`.

## CLI Usage (`msdispatch.exe`)

```bat
msdispatch.exe --hub                 :: Launch Win32Bridge Control Center GUI
msdispatch.exe --tray                :: Launch Taskbar Tray Companion & Clipboard History
msdispatch.exe --tweaks              :: Open Classic Explorer & Win10/11 Tweaks GUI
msdispatch.exe --shells              :: Open Multi-Shell Companion Bridge GUI (Any Shell)
msdispatch.exe --uwp                 :: Open UWP Rename / Disable / Remove Manager GUI
msdispatch.exe --install             :: Backup & install HKCU protocol handlers
msdispatch.exe --uninstall           :: Restore original Windows protocol defaults
msdispatch.exe --status              :: Show active handler status for every ms-* scheme
msdispatch.exe --list                :: List all 175+ built-in routes
msdispatch.exe --test ms-settings:clipboard
msdispatch.exe --export-reg handlers.reg
```

## Building from Source

### Linux Cross-Compile (Host Unit Tests + MinGW-w64 Win64, Win32 & WinXP SP3 + PE Audit)
```bash
chmod +x scripts/build_all.sh
./scripts/build_all.sh v2.0.0
```

### Windows Native (MSVC / Visual Studio + Inno Setup 6)
```bat
cmake -S . -B build-x64 -A x64
cmake --build build-x64 --config Release
ctest --test-dir build-x64 -C Release --output-on-failure
```

## License

MIT License — see [LICENSE](LICENSE).
