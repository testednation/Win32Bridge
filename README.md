<p align="center">
  <img src="docs/icon.png" alt="Win32Bridge Icon" width="112" height="112">
</p>

<h1 align="center">Win32Bridge v3.2.0</h1>

<p align="center">
  <strong>Zero-Dependency Native Win32 Replacement Suite for Windows <code>ms-*://</code> Protocols, WinUI 3-Style Flyouts &amp; UWP Apps</strong><br>
  Pure C/C++17 &bull; Windows XP SP3 (32-bit) through Windows 11 (64-bit) &bull; 30 Icon-Badged Tools &bull; Multi-Shell Ready &bull; 100% Reversible
</p>

---

![Win32Bridge v3.2.0 Modern Fluent Simple Mode](docs/screenshot-simple.png)

## Why Win32Bridge?

Windows 8, 8.1, 10, and 11 route everyday system links (`ms-settings:*`, `ms-availablenetworks:`, `ms-screenclip:`, `ms-windows-defender:`, `ms-photos:`, `microsoft-edge:`, `search-ms:`) into heavy UWP / WinUI / WebView2 processes.

**Win32Bridge** replaces them with **30 instant, native Win32 tools** and **7 pure-C++ WinUI 3 Fluent Design flyouts** compiled into two self-contained executables (`Win32Bridge` + `msdispatch`) that import **only** stock Windows system DLLs — no UWP, no WinUI 3 runtime, no XAML, no WebView2, no `.NET`, and no VC++/MinGW runtime redistributables.

---

## What's New in v3.2.0 — Pro Typography, Redesigned Icon Hub & Remove ALL UWP Apps

* **Executive Typography Cascade** (`win32_ui.h/.cpp`):
  * Automatically resolves **`Segoe UI Variable Display` / `Segoe UI Variable Text`** on Windows 11, **`Segoe UI`** on Windows 10/7, **`Inter`** on Wine/Linux, and **`Cascadia Mono` / `Consolas`** for logs with ClearType antialiasing across every window, tab, card, and ListView.
* **Pro Fluent Main Hub + 32-Icon Pure-GDI Vector Library**:
  * **Simple Mode (`--simple`)**: 6 spacious elevated cards featuring **`44×44` tinted squircle pure-GDI vector icons**, soft-tinted category pills (`NETWORK`, `AUDIO`, `DISPLAY`, `UPDATES`, `TWEAKS`, `CLEANER`), `Open ›` cues, and an elevated bottom action strip with icon-badged setup pills.
  * **Advanced Mode (`--advanced`)**: Replaced legacy `WC_TABCONTROLW` & Win95 `BS_GROUPBOX` wireframes with a sleek **WinUI 3 Segmented Navigation Bar** (with Cobalt Blue active underline), **3 elevated white section cards**, and **unique `32×32` tinted squircle vector icon badges on all 30 Launchpad tiles**.
* **Remove ALL UWP Apps (`--applet uwp`)**:
  * Prominent crimson **`Remove ALL UWP Apps...`** option available in both Simple and Advanced views with a safe 3-way scope prompt:
    * **Recommended**: Uninstalls & deprovisions **all** removable UWP/Appx apps (`AllUsers` + `Online` provisioned) while preserving Microsoft Store & core runtimes (`VCLibs`, `UI.Xaml`, `NET.Native`).
    * **Full Sweep**: Removes **truly all** removable non-framework UWP apps including Microsoft Store.
  * Automatically saves a `.w32b` rollback snapshot + full package backup list (`%APPDATA%\Win32Bridge\uwp_removed_backup.txt`) and applies anti-reinstall policies.
  * Enhanced **`Restore All (Undo)`** also offers 1-click re-registration of built-in Windows AppX manifests.
* **All 7 Flyouts in Pure-C++ WinUI 3 Fluent Design**: Quick Settings (interactive Cobalt Blue sliders & Night Light pill ToggleSwitch), Wi-Fi Networks (4-bar GDI signal meters), Display Projection (dual-monitor vector art + `1`–`4` keycaps), Clipboard History (`PINNED` cards), Emoji & Symbols (6×4 glyph grid), Virtual Desktops, and ScreenClip.

---

## Screenshots

<details open>
<summary><strong>Advanced Mode Control Center (30 Vector-Icon Tools &amp; Fluent Navigation)</strong></summary>

![Win32Bridge v3.2.0 Advanced Mode](docs/screenshot-hub.png)

</details>

<details open>
<summary><strong>UWP Component Manager — Disable Bloat, Rename, or Remove ALL UWP Apps</strong></summary>

![Win32Bridge v3.2.0 UWP Component Manager](docs/screenshot-uwp.png)

</details>

<details open>
<summary><strong>Pure-C++ WinUI 3 Fluent Flyouts (Quick Settings, Clipboard, Projection, Emoji, Desktops &amp; Wi-Fi)</strong></summary>

<p align="center">
  <img src="docs/screenshot-flyout-controls.png" alt="Quick Settings WinUI 3 Flyout" width="380">&nbsp;&nbsp;
  <img src="docs/screenshot-flyout-clipboard.png" alt="Clipboard History WinUI 3 Flyout" width="400">
</p>
<p align="center">
  <img src="docs/screenshot-flyout-project.png" alt="Display Projection WinUI 3 Flyout" width="350">&nbsp;&nbsp;
  <img src="docs/screenshot-flyout-emoji.png" alt="Emoji & Symbols WinUI 3 Flyout" width="365">
</p>
<p align="center">
  <img src="docs/screenshot-flyout-desktops.png" alt="Virtual Desktops WinUI 3 Flyout" width="520">&nbsp;&nbsp;
  <img src="docs/screenshot-flyout-net.png" alt="Wi-Fi Networks WinUI 3 Flyout" width="320">
</p>

</details>

<details>
<summary><strong>Performance, DNS Quick-Switcher, GPU Latency, Power &amp; SMART Drive Health</strong></summary>

![Win32Bridge Performance & DNS](docs/screenshot-perf.png)

</details>

<details>
<summary><strong>Windows Rescue, Cache Cleaner &amp; Automatic Rollback Snapshots</strong></summary>

![Win32Bridge Windows Rescue & Snapshots](docs/screenshot-rescue.png)

</details>

<details>
<summary><strong>Classic Disk Space Analyzer, Context Menu Manager &amp; Local Accounts</strong></summary>

![Win32Bridge Disk Space Analyzer](docs/screenshot-diskspace.png)

</details>

<details>
<summary><strong>Disk &amp; Network I/O Tweaks &amp; Win11 Annoyances Fixes (ucpd.sys, 24H2 SMB, Open File Warning)</strong></summary>

![Win32Bridge Disk & Network I/O Tweaks](docs/screenshot-io.png)

![Win32Bridge Win11 Annoyances & Fixes](docs/screenshot-fixes.png)

</details>

<details>
<summary><strong>Multi-Shell Bridge &amp; Wi-Fi Manager</strong></summary>

![Win32Bridge Multi-Shell Companion Bridge](docs/screenshot-shells.png)

![Win32Bridge Wi-Fi Manager](docs/screenshot-wifi.png)

</details>

---

## Which Download Should I Pick?

Visit the [GitHub Releases](https://github.com/testednation/Win32Bridge/releases) page:

| File | Best For | Inside |
|---|---|---|
| **`Win32Bridge-v3.2.0-Setup.exe`** | **Most Windows 7–11 users** (recommended) | Auto-selects native 64-bit or 32-bit, Start Menu shortcuts, optional auto-tray & clean uninstaller |
| **`Win32Bridge-v3.2.0-win32-Setup.exe`** | **32-bit Windows** (or 32-bit install on 64-bit Windows) | WOW64-hardened 32-bit installer |
| **`Win32Bridge-v3.2.0-win64-portable.zip`** | Portable / USB drive (64-bit) | `Win32Bridge-v3.2.0-x64.exe` + `msdispatch-v3.2.0-x64.exe` |
| **`Win32Bridge-v3.2.0-win32-portable.zip`** | Portable / USB drive (32-bit) | `Win32Bridge-v3.2.0-x86.exe` + `msdispatch-v3.2.0-x86.exe` |
| **`Win32Bridge-v3.2.0-win32-xp-portable.zip`** | **Windows XP SP3 (32-bit, subsystem `5.01`)** | `Win32Bridge-v3.2.0-win32-xp.exe` + `msdispatch-v3.2.0-win32-xp.exe` (audited zero Vista+ static imports) |
| **`Win32Bridge-v3.2.0-win-msvc-*.zip`** | Native Visual Studio MSVC portable builds | Versioned `x64` / `x86` MSVC binaries |
| **`SHA256SUMS.txt`** | Checksum verification | SHA-256 hashes for all release files |

---

## Feature Highlights

### 1. Multi-Shell Companion Bridge (`--applet shells`)
Works with **any** alternative Windows shell — not just Open-Shell:
* **Auto-detects 9 shells**: **Open-Shell**, **ExplorerPatcher**, **StartAllBack**, **Start11**, **RetroBar**, **Windhawk**, **Cairo Desktop**, **bbLean / Blackbox**, and **LiteStep**.
* **Custom Shell `.exe`**: Browse and register any custom shell executable.
* Per-user `HKCU\...\Winlogon\Shell` switcher with **1-click Reset to `explorer.exe`** and a **Classic Desktop Profile** safety guard before disabling UWP `StartMenuExperienceHost`.

### 2. Settings, WinUI 3 Flyouts, Power Tools & Inbox App Replacements (30 Tools)
* **System & Settings**: Wi-Fi Manager (WLANAPI + WPA2/WPA3 XML + Win11 Location fix + `netsh` fallback), WASAPI Sound & VU Peak Meter, Display Resolution/Hz/HDR/DPI/Night Light, Windows Update & Policy Controller (WUA COM + `TargetReleaseVersion` pin + pause + auto-reboot block), Privacy Permissions, Bluetooth & Apps + **Autoruns-Lite**, Default Apps Manager, Classic Tweaks + **Win11 Fixes** (`ucpd.sys`, 24H2 SMB, Open File Warning) + **Disk & Network I/O Tweaks**, **UWP Bloat Manager + Remove ALL UWP Apps**.
* **Performance, Rescue & WinUI 3 Flyouts**: **Performance, DNS, GPU/MPO & Power/SMART Center**, **Windows Rescue, Cache Cleaner & Automatic `.w32b` Rollback Snapshots**, Available Wi-Fi Networks, Quick Settings & Notification Log, 4-Mode Display Projection, **ScreenClip & GDI Annotator**, **Clipboard History**, **Virtual Desktops**, Emoji & Symbols Picker.
* **Classic Built-in Apps & Power Tools**: **Classic Disk Space Analyzer**, **Right-Click Context Menu Manager**, **Classic Local Accounts & Auto-Login**, Windows Defender (WMI), Stopwatch/Timer/World Clock, Package Store (`winget`), WIC Native Photo Viewer, Safe Local & Fast NTFS MFT Search, **WAV Sound Recorder**, and **Webcam Snapshot**.

---

## Global Hotkeys (Taskbar Tray Companion)

| Hotkey | Tool |
|---|---|
| `Ctrl+Alt+A` | Quick Settings & Notification Log |
| `Ctrl+Alt+N` | Available Wi-Fi Networks Flyout |
| `Ctrl+Alt+V` | Clipboard History (Search / Pin / Paste) |
| `Ctrl+Alt+T` | Virtual Desktops & Window Switcher |
| `Ctrl+Alt+S` | ScreenClip & GDI Annotation Editor |
| `Ctrl+Alt+P` | Display Projection (keys `1`–`4`) |
| `Ctrl+Alt+E` | Emoji & Unicode Symbol Picker |
| `Ctrl+Alt+W` | Open Win32Bridge Control Center |

---

## CLI & Testing

```bat
Win32Bridge.exe --simple                       :: Open Clean Beginner Simple Mode
Win32Bridge.exe --advanced                     :: Open Full Advanced Control Center (30 icon tools)
Win32Bridge.exe --applet uwp                   :: Open UWP Manager (Disable / Rename / Remove ALL UWP Apps)
Win32Bridge.exe --applet flyout-controls       :: Open WinUI 3 Quick Settings & Notifications Flyout
Win32Bridge.exe --applet fixes                 :: Open Win11 Annoyances & Fixes (ucpd.sys, SMB, Open File)
Win32Bridge.exe --applet io                    :: Open Reversible Disk, NTFS & Network I/O Tweaks
Win32Bridge.exe --applet perf                  :: Open Performance, DNS, GPU Latency & Power/SMART Center
Win32Bridge.exe --applet rescue                :: Open 1-Click Windows Rescue, Cache Cleaner & Snapshots
Win32Bridge.exe --applet diskspace             :: Open Classic Disk Space Analyzer (Mini WinDirStat)
Win32Bridge.exe --apply-profile my.w32b --silent :: Silent USB / fresh-install deployment
Win32Bridge.exe --tray                         :: Start Taskbar Tray Companion (with Power Plan switcher)
Win32Bridge.exe --self-test                    :: Run built-in Win32 self-test
msdispatch.exe --install                       :: Backup & register HKCU ms-* protocol handlers
msdispatch.exe --uninstall                     :: Restore stock Windows protocol handlers
```

### Build & Functional Test from Source (Linux + MinGW-w64 + Wine64)
```bash
./scripts/build_all.sh v3.2.0           # Linux unit tests + Win64/Win32/WinXP SP3 builds + PE audit
./scripts/functional_test.sh v3.2.0     # Wine64 --self-test, --apply-profile, CLI & 26 live GUI smoke tests
```

### Build on Windows (MSVC)
```bat
cmake -S . -B build-x64 -A x64
cmake --build build-x64 --config Release
ctest --test-dir build-x64 -C Release --output-on-failure
```

## License

MIT License — see [LICENSE](LICENSE).

**Mirrors:** [GitHub](https://github.com/testednation/Win32Bridge) · [GitLab](https://gitlab.com/ibay770/win32bridge) · [GitFlic](https://gitflic.ru/project/ibay770/win32bridge)
