# Win32Bridge (v1.3.1)

**Win32Bridge** is a zero-dependency C/C++17 native Win32 replacement suite for Windows 8, 8.1, 10, and 11 `ms-*://` URI protocols — replacing `SystemSettings.exe`, `ShellExperienceHost.exe`, WebView2 flyouts, and inbox UWP/Store apps with fast, lightweight native Win32 tools.

![Win32Bridge v1.3.1 Classic Win32 Control Center](docs/screenshot-hub.png)

## What's New in v1.3.1

* **First-Class 32-Bit (`x86` / `i686`) Support & Standalone 32-Bit Installer (`Win32Bridge-v1.3.1-win32-Setup.exe`)**:
  * Dedicated 32-bit Inno Setup installer (`Win32Bridge-v1.3.1-win32-Setup.exe`) alongside the Unified (`Win32Bridge-v1.3.1-Setup.exe`) installer and 32-bit/64-bit portable ZIPs (MinGW & MSVC).
  * Full **WOW64 safety** when running 32-bit binaries on 64-bit Windows: native 64-bit IFEO & policy registry keys (`KEY_WOW64_64KEY`), `Sysnative` PowerShell/takeown/icacls routing, 64+32-bit Uninstall hive enumeration, and `%ProgramW6432%` Defender lookup.

## What's New in v1.3.0

![Win32Bridge v1.3.0 UWP Component Manager](docs/screenshot-uwp.png)

* **UWP Component Manager — Rename, Disable, Remove & 1-Click Restore (`Win32Bridge.exe --applet uwp` / `msdispatch.exe --uwp`)**:
  * Catalogs **42 Windows 8–11 UWP SystemApps, Inbox Store packages, and UWP background services** grouped into 3 beginner safety tiers (`Safe (Bloat)`, `Win32Bridge Replaced`, `Advanced (Shell)`).
  * **Disable (IFEO + Services + Policies)**: Safely blocks UWP executables via `Image File Execution Options` (`msdispatch.exe --noop`), disables selected UWP services while backing up original start types, and sets anti-bloat policies — zero files deleted!
  * **Rename (`.w32b_disabled`)**: Stops selected SystemApps (`SystemSettings.exe`, `ShellExperienceHost`, `StartMenuExperienceHost`, `SecHealthUI`, `ContentDeliveryManager`, etc.) and renames them to `*.w32b_disabled` (with automatic ACL handling when elevated) so Windows cannot spawn them while keeping every file intact for instant restore.
  * **Remove (Appx Purge)**: Uninstalls selected Appx & Provisioned packages for All Users via sanitized PowerShell scripts.
  * **1-Click Restore All**: Reverses every Win32Bridge IFEO key, `.w32b_disabled` rename, policy toggle, and service start type from `%APPDATA%\Win32Bridge\uwp_undo.manifest`.
  * Built-in **Restart as Admin (UAC)** button, 1-click presets (*Safe Bloat Only*, *Win32Bridge Replaced*, *Select ALL UWP*), and plain-English tooltips on every control.

## Highlights

* **Beginner-Friendly Classic Win32 GUI & Tooltips**: Categorized Launchpad (`System & Settings`, `Quick Popups`, `Classic Built-in Apps`), one-click **Quick Enable**, **UWP Manager**, built-in **Beginner Guide**, and plain-English native Win32 balloon tooltips (`TOOLTIPS_CLASSW`) across every applet, flyout, and inbox app.
* **Zero external runtime dependencies**: Statically linked Win32 C++17 binaries importing **only** stock Windows system DLLs (no UWP, no WinUI/XAML, no WebView2, no .NET, no MinGW/VC++ redistributables).
* **Unified Installer & Portable Archives**: Shipped as a single Unified Inno Setup Installer (`Win32Bridge-v1.3.0-Setup.exe`, auto-selecting x64/x86) plus portable Win64/Win32 ZIP builds (both MSVC and MinGW-w64).
* **Two-binary architecture**:
  * `msdispatch.exe` — Ultra-lightweight protocol router & CLI, dispatching `ms-*` URIs directly to classic Control Panel CPLs/MSCs, your default Win32 browser, silent security/bloat stubs, or `Win32Bridge.exe` applets.
  * `Win32Bridge.exe` — Classic Win32 Control Center hub, **Taskbar Tray Companion (`--tray`)**, and **16 native Win32 applets, Shell Flyouts, and Inbox App replacements**.
* **Safe reversible Registry Manager**: Installs per-user (`HKCU\Software\Classes\<scheme>`) overrides (including clearing `DelegateExecute` for `ms-settings:`), automatically saves pre-install snapshots to `%APPDATA%\Win32Bridge\backups\`, exports offline `.reg` files, and restores Windows defaults in one click (and automatically on uninstall).

## What's New in v1.2.0

* **Redesigned Beginner-Friendly Control Center GUI**: Welcome/Quick-Start header bar (`Quick Enable`, `Start Tray Companion`, `Beginner Guide (?)`), symmetrically grouped categories, and new `Power & Battery` quick tile.
* **Native Win32 Multi-Line Balloon Tooltips Everywhere**: Hover any button, slider, checkbox, or input across the Hub, Wi-Fi, Sound, Display, Windows Update, Privacy, Quick Controls, Defender, and Package Store UIs for instant plain-English guidance.
* **Fixed Win32 Ampersand Escaping (`&&`)**: Verified via automated Wine64 + Xvfb GUI rendering so every button, tab, groupbox, and tray menu displays literal `&` cleanly.

## What's New in v1.1.0

* **Taskbar Tray Companion & Win10/11 Click Interceptor (`Win32Bridge.exe --tray`)**:
  * Resident Win32 notification-area icon (`Shell_NotifyIconW`) surviving `explorer.exe` restarts (`TaskbarCreated`).
  * Left-click opens **Quick Controls**, Middle-click opens **Available Networks**, Right-click opens full menu.
  * Optional low-level taskbar hook (`WH_MOUSE_LL`) intercepting clicks on the Win10/11 taskbar **Quick Settings** cluster and **Clock** (hold `Shift` while clicking to bypass to stock Windows).
  * Global hotkeys: `Ctrl+Alt+A` (Quick Controls), `Ctrl+Alt+N` (Wi-Fi Flyout), `Ctrl+Alt+S` (ScreenClip), `Ctrl+Alt+P` (Projection), `Ctrl+Alt+E` (Emoji Picker), `Ctrl+Alt+W` (Hub).
  * One-click **Start with Windows** (`HKCU\...\Run`) toggle.
* **Full WPA2-PSK / WPA3-SAE / Open Wi-Fi XML Profile Creator**:
  * Native Win32 passphrase & hidden-network modal dialog integrated into both the **Wi-Fi Manager** applet and the **Available Networks** flyout.
  * Generates standards-compliant `WLANProfile/v1` XML (with hex-encoded SSIDs, XML entity escaping, WPA3 `transitionMode`, and `nonBroadcast` support) and calls `WlanSetProfile` + `WlanConnect`, plus **Forget Profile** (`WlanDeleteProfile`).
* **Unified Inno Setup 6 Installer (`Win32Bridge-v1.1.0-Setup.exe`)**:
  * Installs x64 on 64-bit Windows and x86 on 32-bit Windows, with checkboxes to register `ms-*` handlers, enable Tray Companion at login, and automatically restore Windows defaults on uninstall.

## Included Win32 Replacements

### 1. Settings Gap-Fill Applets (`ms-settings:*` — 120+ pages routed)
* **Classic CPL/MSC Direct Routes**: Automatically routes surviving Windows applets (`ncpa.cpl`, `mmsys.cpl`, `powercfg.cpl`, `timedate.cpl`, `intl.cpl`, `sysdm.cpl`, `appwiz.cpl`, `netplwiz.exe`, `lusrmgr.msc`, `diskmgmt.msc`, `cleanmgr.exe`, `rstrui.exe`, `slui.exe`, etc.).
* **Wi-Fi & Network Manager** (`ms-settings:network-wifi`): Native `wlanapi.dll` + `iphlpapi.dll` scanner, WPA2/WPA3/Open XML profile creator (`WlanSetProfile`), Connect/Disconnect/Forget, adapter IPv4 overview, and quick links to `ncpa.cpl` / proxy / VPN.
* **WASAPI Sound & Per-App Mixer** (`ms-settings:sound`, `ms-settings:apps-volume`): Native `IMMDeviceEnumerator` / `IAudioEndpointVolume` / `IAudioSessionManager2` master & per-application volume/mute controls.
* **Display, Refresh Rate & Night Light** (`ms-settings:display`, `ms-settings:nightlight`): `EnumDisplayDevices` / `ChangeDisplaySettingsEx` resolution & refresh-rate switcher + GDI `SetDeviceGammaRamp` color warmth control.
* **Classic Windows Update Client** (`ms-settings:windowsupdate*`): Native **WUA COM API** (`IUpdateSession`, `IUpdateSearcher`, `IUpdateDownloader`, `IUpdateInstaller`) for manual update checking, installation, and history viewing.
* **Privacy & App Permissions** (`ms-settings:privacy*`): Direct GUI over `HKCU\...\CapabilityAccessManager\ConsentStore` + Advertising ID toggle.
* **Bluetooth, Installed Apps & Startup Manager** (`ms-settings:bluetooth`, `ms-settings:appsfeatures`, `ms-settings:startupapps`): Native `BluetoothAPIs.dll` paired-device manager, Registry `Uninstall` (x64 + WOW6432Node) uninstaller, and `Run` startup manager.

### 2. Native Shell Flyouts
* `ms-availablenetworks:` — Instant bottom-right Win32 Wi-Fi popup (`wlanapi.dll` + WPA2/WPA3 passphrase prompt).
* `ms-actioncenter:` / `ms-controlcenter:` — Bottom-right Quick Controls popup (WASAPI volume, DDC/CI `dxva2.dll` brightness with gamma fallback, Night Light toggle, Sleep, quick launchers).
* `ms-projection:` — 4-mode Display Projection popup calling Win32 `SetDisplayConfig` (`SDC_TOPOLOGY_*`).
* `ms-screenclip:` / `ms-screensketch:` — Fullscreen dimmed region screenshot clipper copying to clipboard (`CF_BITMAP`) + Shift-drag WIC PNG saving (`windowscodecs.dll`).
* `ms-inputapp:` — Win32 Emoji & Unicode symbol picker injecting directly via `SendInput(KEYEVENTF_UNICODE)`.

### 3. Inbox App Replacements & Security Protections
* `ms-windows-defender:` / `windowsdefender:` — Native WMI (`ROOT\Microsoft\Windows\Defender`) Defender Dashboard + `MpCmdRun.exe` Quick/Full scans and signature updates.
* `ms-clock:` — High-resolution `QueryPerformanceCounter` Stopwatch with laps, Countdown Timer, and World Clock.
* `ms-windows-store:` — Zero-UWP Win32 Package Store GUI wrapping `winget` (search, install, list, upgrade all).
* `ms-photos:` — Instant native **WIC** (`IWICImagingFactory`) Photo Viewer with zoom, fit, 90° rotation, and folder navigation.
* `search-ms:` — Safe Win32 Local File Search that **explicitly blocks remote UNC/SMB & WebDAV phishing `crumb=location:` parameters**.
* `microsoft-edge:` — Extracts embedded `http(s)` URLs (including double-encoded Windows Search URLs, rejecting `javascript:`/`file:`) and opens your real default Win32 browser.
* **Bloat & Risk Stubs**: Safely neuters `ms-msdt:` (Follina CVE-2022-30190), `ms-widgets:`, `ms-copilot:`, `ms-getstarted:`, `ms-feedback-hub:`, `ms-contact-support:`, and `ms-cxh:`.

## CLI Usage (`msdispatch.exe`)

```bat
msdispatch.exe --hub                 :: Launch Win32Bridge Control Center GUI
msdispatch.exe --tray                :: Launch Taskbar Tray Companion & click interceptor
msdispatch.exe --install             :: Backup & install HKCU protocol handlers
msdispatch.exe --uninstall           :: Restore original Windows protocol defaults
msdispatch.exe --status              :: Show active handler status for every ms-* scheme
msdispatch.exe --list                :: List all 170+ built-in routes
msdispatch.exe --test ms-settings:display
msdispatch.exe --export-reg handlers.reg
msdispatch.exe "ms-settings:network-wifi"
```

## Building from Source

### Linux Cross-Compile (MinGW-w64 Win64 & Win32 + Host Unit Tests)
```bash
chmod +x scripts/build_all.sh
./scripts/build_all.sh v1.1.0
```

### Windows Native (MSVC / Visual Studio + Inno Setup 6)
```bat
cmake -S . -B build-x64 -A x64
cmake --build build-x64 --config Release
ctest --test-dir build-x64 -C Release --output-on-failure
```

## License

MIT License — see [LICENSE](LICENSE).
