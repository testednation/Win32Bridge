<p align="center">
  <img src="docs/icon.png" alt="Win32Bridge Icon" width="112" height="112">
</p>

<h1 align="center">Win32Bridge v2.3.0</h1>

<p align="center">
  <strong>Zero-Dependency Native Win32 Replacement Suite for Windows <code>ms-*://</code> Protocols, Flyouts &amp; UWP Apps</strong><br>
  Pure C/C++17 &bull; Windows XP SP3 (32-bit) through Windows 11 (64-bit) &bull; Multi-Shell Ready &bull; 100% Reversible
</p>

---

![Win32Bridge v2.3.0 Clean Beginner Simple Mode](docs/screenshot-simple.png)

## Why Win32Bridge?

Windows 8, 8.1, 10, and 11 route everyday system links (`ms-settings:*`, `ms-availablenetworks:`, `ms-screenclip:`, `ms-windows-defender:`, `ms-photos:`, `microsoft-edge:`, `search-ms:`) into heavy UWP / WinUI / WebView2 processes.

**Win32Bridge** replaces them with **26 instant, classic native Win32 tools** compiled into two self-contained executables (`Win32Bridge` + `msdispatch`) that import **only** stock Windows system DLLs — no UWP, no XAML, no WebView2, no `.NET`, and no VC++/MinGW runtime redistributables.

---

## What's New in v2.3.0

* **Decluttered Beginner-First Simple Mode (Zero Duplicate Clutter)**:
  * **Calm 6-Card Control Center**: Simple Mode now opens with a clean 2-button header (`Guide?` + `Advanced Mode >>`), **6 spacious everyday cards** (**Wi-Fi & Internet**, **Sound & Volume**, **Display & Night Light**, **Windows Updates**, **Classic Start & Tweaks**, **Clean Windows Bloat**), and **2 non-duplicated bottom actions** (`Enable Win32Bridge (1-Click Safe Setup)` which activates hooks + starts the tray together, and `More Tools & Advanced Settings >>`).
  * **Beginner Safe View + `Advanced >>` Toggle Inside Key Applets**:
    * **Wi-Fi Manager**: Shows a clean Wi-Fi list + 4 essential actions (`Scan Wi-Fi`, `Connect`, `Disconnect`, `Fix Win11 Wi-Fi Scan`) — hiding `Hidden SSID`, `Forget`, `ncpa.cpl`, `inetcpl.cpl`, `rasphone`, and raw IPv4 adapter tables until `Advanced >>` is clicked.
    * **UWP Bloat Cleaner**: Shows **only Safe Bloat** items in Beginner Safe Mode (hiding core Windows components, preset clutter, `.w32b_disabled` Rename, `Appx Purge`, and developer logs until `Advanced >>` is clicked).
    * **Classic Tweaks & Multi-Shell Bridge**: Shows the 5 safest everyday tweaks + clean 3-button shell launcher in Simple View, tucking extra registry tweaks, Custom `.exe` registration, `HKCU Winlogon\Shell` overrides, and the Classic Desktop Profile guard cleanly into `Advanced >>`.
* **Built on v2.2.0 Executive Win32 Chrome**:
  * Unified Deep-Navy + Gold branded headers, cool-alabaster canvas, seamless white tab pages, and Explorer-styled ListViews across all 23 UI modules — 100% Windows XP SP3 (`5.01`) through Windows 11 compatible.

---

## Screenshots

<details open>
<summary><strong>Advanced Mode Control Center (26 Classic Tools)</strong></summary>

![Win32Bridge v2.3.0 Advanced Mode](docs/screenshot-hub.png)

</details>

<details>
<summary><strong>Multi-Shell Companion Bridge (Beginner View &amp; Advanced Toggle)</strong></summary>

![Win32Bridge Multi-Shell Companion Bridge](docs/screenshot-shells.png)

</details>

<details>
<summary><strong>Wi-Fi &amp; Network Manager (Clean Simple View + Win11 Fix)</strong></summary>

![Win32Bridge Wi-Fi Manager](docs/screenshot-wifi.png)

</details>

<details>
<summary><strong>UWP Component Manager (Beginner Safe Bloat View + 1-Click Undo)</strong></summary>

![Win32Bridge UWP Component Manager](docs/screenshot-uwp.png)

</details>

---

## Which Download Should I Pick?

Visit the [GitHub Releases](https://github.com/testednation/Win32Bridge/releases) page:

| File | Best For | Inside |
|---|---|---|
| **`Win32Bridge-v2.3.0-Setup.exe`** | **Most Windows 7–11 users** (recommended) | Auto-selects native 64-bit or 32-bit, Start Menu shortcuts, optional auto-tray & clean uninstaller |
| **`Win32Bridge-v2.3.0-win32-Setup.exe`** | **32-bit Windows** (or 32-bit install on 64-bit Windows) | WOW64-hardened 32-bit installer |
| **`Win32Bridge-v2.3.0-win64-portable.zip`** | Portable / USB drive (64-bit) | `Win32Bridge-v2.3.0-x64.exe` + `msdispatch-v2.3.0-x64.exe` |
| **`Win32Bridge-v2.3.0-win32-portable.zip`** | Portable / USB drive (32-bit) | `Win32Bridge-v2.3.0-x86.exe` + `msdispatch-v2.3.0-x86.exe` |
| **`Win32Bridge-v2.3.0-win32-xp-portable.zip`** | **Windows XP SP3 (32-bit, subsystem `5.01`)** | `Win32Bridge-v2.3.0-win32-xp.exe` + `msdispatch-v2.3.0-win32-xp.exe` (audited zero Vista+ static imports) |
| **`Win32Bridge-v2.3.0-win-msvc-*.zip`** | Native Visual Studio MSVC portable builds | Versioned `x64` / `x86` MSVC binaries |
| **`SHA256SUMS.txt`** | Checksum verification | SHA-256 hashes for all release files |

---

## Feature Highlights

### 1. Multi-Shell Companion Bridge (`--applet shells`)
Works with **any** alternative Windows shell — not just Open-Shell:
* **Auto-detects 9 shells**: **Open-Shell**, **ExplorerPatcher**, **StartAllBack**, **Start11**, **RetroBar**, **Windhawk**, **Cairo Desktop**, **bbLean / Blackbox**, and **LiteStep**.
* **Custom Shell `.exe`**: Browse and register any custom shell executable.
* Per-user `HKCU\...\Winlogon\Shell` switcher with **1-click Reset to `explorer.exe`** and a **Classic Desktop Profile** safety guard before disabling UWP `StartMenuExperienceHost`.

### 2. Settings, Flyouts & Inbox App Replacements (26 Tools)
* **System & Settings**: Wi-Fi Manager (WLANAPI + WPA2/WPA3 XML + Win11 Location fix + `netsh` fallback), WASAPI Sound & VU Peak Meter + Playback Device Switcher, Display Resolution/Hz/HDR/DPI/Night Light, Classic Windows Update (WUA COM), Privacy Permissions, Bluetooth & Installed Apps/Startup, Default Apps Manager (`AssocQueryStringW`), Classic Explorer & Win10/11 Tweaks, UWP Manager (Rename `.w32b_disabled` / Disable IFEO / Remove Appx / 1-Click Restore).
* **Shell Flyouts**: Available Wi-Fi Networks, Quick Controls & Notification Log, 4-Mode Display Projection, **ScreenClip & GDI Annotation Editor** (Pen, Highlighter, Arrow, Rectangle, Redact Box, Undo, PNG/BMP), **Clipboard History** (Search/Pin/Paste), **Virtual Desktops & Window Switcher**, Emoji & Symbol Picker.
* **Classic Built-in Apps**: Windows Defender (WMI + `MpCmdRun`), Stopwatch/Timer/World Clock, Package Store (`winget`), WIC Native Photo Viewer, Safe Local & Fast NTFS MFT Search (blocks remote UNC/SMB `search-ms:` phishing), **WAV Sound Recorder (44.1 kHz PCM)**, and **Webcam Snapshot (`avicap32.dll`)**.
* **Customization & Portability**: Custom Route Override Editor for all 175+ `ms-*` routes, **Auto / Light / Dark Titlebar / Classic 3D** Theme Engine, and single-file **`.w32b` Profile Export/Import**.

---

## Global Hotkeys (Taskbar Tray Companion)

| Hotkey | Tool |
|---|---|
| `Ctrl+Alt+A` | Quick Controls & Notification Log |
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
Win32Bridge.exe --simple                :: Open Clean Beginner Simple Mode
Win32Bridge.exe --advanced              :: Open Full Advanced Control Center (26 tools)
Win32Bridge.exe --tray                  :: Start Taskbar Tray Companion & Clipboard listener
Win32Bridge.exe --self-test             :: Run built-in Win32 self-test (icon, routes, netsh parser)
msdispatch.exe --install                :: Backup & register HKCU ms-* protocol handlers
msdispatch.exe --uninstall              :: Restore stock Windows protocol handlers
msdispatch.exe --test ms-settings:network-wifi
```

### Build & Functional Test from Source (Linux + MinGW-w64 + Wine64)
```bash
./scripts/build_all.sh v2.3.0           # Linux unit tests + Win64/Win32/WinXP SP3 builds + PE audit
./scripts/functional_test.sh v2.3.0     # Wine64 --self-test, CLI, .reg export & 12 live GUI smoke tests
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
