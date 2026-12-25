<p align="center">
  <img src="docs/icon.png" alt="Win32Bridge Icon" width="112" height="112">
</p>

<h1 align="center">Win32Bridge v2.5.0</h1>

<p align="center">
  <strong>Zero-Dependency Native Win32 Replacement Suite for Windows <code>ms-*://</code> Protocols, Flyouts &amp; UWP Apps</strong><br>
  Pure C/C++17 &bull; Windows XP SP3 (32-bit) through Windows 11 (64-bit) &bull; Multi-Shell Ready &bull; 100% Reversible
</p>

---

![Win32Bridge v2.5.0 Clean Beginner Simple Mode](docs/screenshot-simple.png)

## Why Win32Bridge?

Windows 8, 8.1, 10, and 11 route everyday system links (`ms-settings:*`, `ms-availablenetworks:`, `ms-screenclip:`, `ms-windows-defender:`, `ms-photos:`, `microsoft-edge:`, `search-ms:`) into heavy UWP / WinUI / WebView2 processes.

**Win32Bridge** replaces them with **26 instant, classic native Win32 tools** compiled into two self-contained executables (`Win32Bridge` + `msdispatch`) that import **only** stock Windows system DLLs — no UWP, no XAML, no WebView2, no `.NET`, and no VC++/MinGW runtime redistributables.

---

## What's New in v2.5.0

* **Reversible Disk, NTFS & Network I/O Tweaks (`--applet io` — Beginner Simple View + `Advanced >>` + 1-Click Reverse All)**:
  * **Simple View (5 Safest Everyday Disk/NTFS I/O Tweaks)**:
    * **Disable NTFS Last Access Timestamp Updates** (`NtfsDisableLastAccessUpdate=0x80000001`, reverses to `0x80000002`) — cuts redundant metadata writes on SSDs/HDDs.
    * **Disable Legacy 8.3 DOS Short Filenames** (`NtfsDisable8dot3NameCreation=1`, reverses to `2`) — speeds up large directories, builds, and installs.
    * **Increase NTFS Metadata Cache** (`NtfsMemoryUsage=2`, reverses to `1`) — enlarges NTFS paged-pool cache for faster file browsing & searches.
    * **Enable Win32 Long File Paths (`>260` chars)** (`LongPathsEnabled=1`, reverses to `0`) — prevents deep-folder copy/extract I/O failures.
    * **Disable Windows Search Indexer (`WSearch`)** — stops background disk thrashing immediately via native `advapi32` SCM (1-click restore to Auto-Start).
  * **Advanced View (`Advanced >>` — 3 Power-User I/O Tweaks)**:
    * **Disable `SysMain` / Superfetch** service (instant stop/disable & 1-click restore).
    * **Disable MMCSS Network Throttling Index** (`NetworkThrottlingIndex=0xFFFFFFFF`, reverses to `10`) — lifts Windows' 10-packet/ms multimedia LAN/SMB throttle.
    * **Disable Paging Executive** (`DisablePagingExecutive=1`, reverses to `0`) — keeps Windows kernel & drivers resident in physical RAM (8 GB+ RAM).
  * **Portable `.w32b` Profile Support**: All 8 I/O tweaks export and import cleanly in `.w32b` bundles alongside Explorer tweaks, Win11 fixes, and protocol routes.
* **Windows 11 Annoyances & Compatibility Fixes (`--applet fixes` — 1-Click Disable & 1-Click Reverse All)**:
  * **Disable / Reverse `ucpd.sys` (User Choice Protection Driver)** + `\Microsoft\Windows\AppxDeploymentClient\UCPD velocity` scheduled task.
  * **Fix Windows 11 24H2+ Network Sharing / NAS / SMB Issues** (`AllowInsecureGuestAuth=1`, `RequireSecuritySignature=0`, `EnableLinkedConnections=1`, `FDResPub`/`fdPHost`).
  * **Disable / Reverse "Open File - Security Warning" Popups** (`SaveZoneInformation=1`, `LowRiskFileTypes`, Local Intranet Zone `1806=0`).
  * Plus reversible Win11 Ads/Tips/SCOOBE, Telemetry, SmartScreen, WU Driver Overwrite block, and Fast Startup toggles.

---

## Screenshots

<details open>
<summary><strong>Disk &amp; Network I/O Tweaks (NTFS, Long Paths, WSearch, SysMain, Network Throttling &amp; 1-Click Undo)</strong></summary>

![Win32Bridge v2.5.0 Disk & Network I/O Tweaks](docs/screenshot-io.png)

</details>

<details>
<summary><strong>Win11 Annoyances &amp; Fixes (ucpd.sys, 24H2 SMB Sharing, Open File Warning &amp; 1-Click Reverse)</strong></summary>

![Win32Bridge v2.5.0 Win11 Annoyances & Fixes](docs/screenshot-fixes.png)

</details>

<details>
<summary><strong>Advanced Mode Control Center (26 Classic Tools)</strong></summary>

![Win32Bridge v2.5.0 Advanced Mode](docs/screenshot-hub.png)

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
| **`Win32Bridge-v2.5.0-Setup.exe`** | **Most Windows 7–11 users** (recommended) | Auto-selects native 64-bit or 32-bit, Start Menu shortcuts, optional auto-tray & clean uninstaller |
| **`Win32Bridge-v2.5.0-win32-Setup.exe`** | **32-bit Windows** (or 32-bit install on 64-bit Windows) | WOW64-hardened 32-bit installer |
| **`Win32Bridge-v2.5.0-win64-portable.zip`** | Portable / USB drive (64-bit) | `Win32Bridge-v2.5.0-x64.exe` + `msdispatch-v2.5.0-x64.exe` |
| **`Win32Bridge-v2.5.0-win32-portable.zip`** | Portable / USB drive (32-bit) | `Win32Bridge-v2.5.0-x86.exe` + `msdispatch-v2.5.0-x86.exe` |
| **`Win32Bridge-v2.5.0-win32-xp-portable.zip`** | **Windows XP SP3 (32-bit, subsystem `5.01`)** | `Win32Bridge-v2.5.0-win32-xp.exe` + `msdispatch-v2.5.0-win32-xp.exe` (audited zero Vista+ static imports) |
| **`Win32Bridge-v2.5.0-win-msvc-*.zip`** | Native Visual Studio MSVC portable builds | Versioned `x64` / `x86` MSVC binaries |
| **`SHA256SUMS.txt`** | Checksum verification | SHA-256 hashes for all release files |

---

## Feature Highlights

### 1. Multi-Shell Companion Bridge (`--applet shells`)
Works with **any** alternative Windows shell — not just Open-Shell:
* **Auto-detects 9 shells**: **Open-Shell**, **ExplorerPatcher**, **StartAllBack**, **Start11**, **RetroBar**, **Windhawk**, **Cairo Desktop**, **bbLean / Blackbox**, and **LiteStep**.
* **Custom Shell `.exe`**: Browse and register any custom shell executable.
* Per-user `HKCU\...\Winlogon\Shell` switcher with **1-click Reset to `explorer.exe`** and a **Classic Desktop Profile** safety guard before disabling UWP `StartMenuExperienceHost`.

### 2. Settings, Flyouts & Inbox App Replacements (26 Tools)
* **System & Settings**: Wi-Fi Manager (WLANAPI + WPA2/WPA3 XML + Win11 Location fix + `netsh` fallback), WASAPI Sound & VU Peak Meter + Playback Device Switcher, Display Resolution/Hz/HDR/DPI/Night Light, Classic Windows Update (WUA COM), Privacy Permissions, Bluetooth & Installed Apps/Startup, Default Apps Manager (`AssocQueryStringW`), Classic Explorer & Win10/11 Tweaks + **Win11 Annoyances & Fixes** (`ucpd.sys`, 24H2 SMB sharing, Open File Warning, ads/telemetry) + **Disk & Network I/O Tweaks** (NTFS Last Access, 8.3 names, NTFS cache, Long Paths, WSearch/SysMain, MMCSS Network Throttling, Paging Executive), UWP Manager (Rename `.w32b_disabled` / Disable IFEO / Remove Appx / 1-Click Restore).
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
Win32Bridge.exe --applet fixes          :: Open Win11 Annoyances & Fixes (ucpd.sys, SMB, Open File)
Win32Bridge.exe --applet io             :: Open Reversible Disk, NTFS & Network I/O Tweaks
Win32Bridge.exe --tray                  :: Start Taskbar Tray Companion & Clipboard listener
Win32Bridge.exe --self-test             :: Run built-in Win32 self-test (icon, routes, netsh parser)
msdispatch.exe --install                :: Backup & register HKCU ms-* protocol handlers
msdispatch.exe --uninstall              :: Restore stock Windows protocol handlers
msdispatch.exe --test ms-settings:network-wifi
```

### Build & Functional Test from Source (Linux + MinGW-w64 + Wine64)
```bash
./scripts/build_all.sh v2.5.0           # Linux unit tests + Win64/Win32/WinXP SP3 builds + PE audit
./scripts/functional_test.sh v2.5.0     # Wine64 --self-test, CLI, .reg export & 14 live GUI smoke tests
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
