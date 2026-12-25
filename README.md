<p align="center">
  <img src="docs/icon.png" alt="Win32Bridge Icon" width="112" height="112">
</p>

<h1 align="center">Win32Bridge v3.0.0</h1>

<p align="center">
  <strong>Zero-Dependency Native Win32 Replacement Suite for Windows <code>ms-*://</code> Protocols, Flyouts &amp; UWP Apps</strong><br>
  Pure C/C++17 &bull; Windows XP SP3 (32-bit) through Windows 11 (64-bit) &bull; 30 Classic Tools &bull; Multi-Shell Ready &bull; 100% Reversible
</p>

---

![Win32Bridge v3.0.0 Clean Beginner Simple Mode](docs/screenshot-simple.png)

## Why Win32Bridge?

Windows 8, 8.1, 10, and 11 route everyday system links (`ms-settings:*`, `ms-availablenetworks:`, `ms-screenclip:`, `ms-windows-defender:`, `ms-photos:`, `microsoft-edge:`, `search-ms:`) into heavy UWP / WinUI / WebView2 processes.

**Win32Bridge** replaces them with **30 instant, classic native Win32 tools** compiled into two self-contained executables (`Win32Bridge` + `msdispatch`) that import **only** stock Windows system DLLs — no UWP, no XAML, no WebView2, no `.NET`, and no VC++/MinGW runtime redistributables.

---

## What's New in v3.0.0

* **Automatic Safety Snapshots, Rollback History & Silent USB Deployment (`--applet snapshots` / `--apply-profile`)**:
  * Automatically saves a timestamped `.w32b` rollback snapshot before applying tweaks, Win11 fixes, I/O tweaks, GPU/Update policies, or profile imports — roll back to any previous state in 1 click!
  * **Silent CLI Deployment**: `Win32Bridge.exe --apply-profile mypc.w32b --silent` configures fresh Windows installs from a USB drive in seconds.
* **Performance, DNS Quick-Switcher, GPU Latency, Power & SMART Drive Health (`--applet perf` / `--applet gpu` / `--applet power`)**:
  * **DNS & Network Latency**: 1-click per-adapter DNS switching (**DHCP**, **Cloudflare `1.1.1.1`**, **Quad9 `9.9.9.9`**, **Google `8.8.8.8`**, **AdGuard DNS**), Flush DNS, Reset Winsock, RSS/Auto-Tuning, and reversible Nagle disable (`TcpAckFrequency=1`, `TCPNoDelay=1`).
  * **GPU & Input Latency**: 100% reversible **Disable MPO** (`OverlayTestMode=5` — fixes Win11 black screens & browser flicker), **Disable Game DVR**, **Disable Mouse Acceleration** (live `SPI_SETMOUSE`), **HAGS**, and **Win32PrioritySeparation** presets.
  * **Power Plans & SMART Health**: Power Plan switcher (also in the Taskbar Tray right-click menu!), **Ultimate Performance** unlocker, **Disable USB Selective Suspend**, **Hibernate (`hiberfil.sys`) Off/On**, Unhide CPU Boost Mode, and native `DeviceIoControl` **SMART Drive Health & Capacity Inspector**.
* **Windows Update Policy Controller (`--applet update`) & 1-Click Windows Rescue (`--applet rescue`)**:
  * Pin your Windows release (`TargetReleaseVersion` 23H2 / 24H2 / 22H2), block forced auto-reboots (`NoAutoRebootWithLoggedOnUsers=1`), pause updates 35 or 365 days, or 1-click **Resume & Clear All Policies**.
  * **1-Click Windows Rescue & Cache Cleaner**: Rebuild Icon & Thumbnail Cache, Reset Print Spooler & clear stuck print jobs, clean `%TEMP%` + DirectX/NVIDIA/AMD GPU shader caches, Reset Network Stack, Create Windows System Restore Point (`SRSetRestorePointW`), and launch `sfc /scannow` & `DISM /RestoreHealth`.
* **Classic Disk Space Analyzer, Context Menu Manager, Local Accounts & Autoruns-Lite (`--applet diskspace` / `contextmenu` / `accounts` / `apps`)**:
  * **Disk Space Analyzer** (replaces `ms-settings:storagesense`): Pure-GDI proportional usage bar + ranked folder/file scanner with Recycle Bin cleanup.
  * **Context Menu Manager**: 1-click reversible HKCU classic verbs (**Open Command Prompt Here**, **Copy Full Path**, **SHA-256 File Hash**, **Take Ownership**) + safe reversible `-CLSID` `ContextMenuHandlers` disabler.
  * **Classic Local User Accounts & Auto-Login** (replaces `ms-settings:accounts` — works on **Windows Home**!): Manage offline local users, passwords, and reversible `AutoAdminLogon`.
  * **Autoruns-Lite**: Scans `HKCU/HKLM Run/RunOnce`, Startup folders, and non-Microsoft services with safe reversible Disable/Re-enable.

---

## Screenshots

<details open>
<summary><strong>Advanced Mode Control Center (30 Classic Win32 Tools)</strong></summary>

![Win32Bridge v3.0.0 Advanced Mode](docs/screenshot-hub.png)

</details>

<details open>
<summary><strong>Performance, DNS Quick-Switcher, GPU Latency, Power &amp; SMART Drive Health</strong></summary>

![Win32Bridge v3.0.0 Performance & DNS](docs/screenshot-perf.png)

</details>

<details open>
<summary><strong>Windows Rescue, Cache Cleaner &amp; Automatic Rollback Snapshots</strong></summary>

![Win32Bridge v3.0.0 Windows Rescue & Snapshots](docs/screenshot-rescue.png)

</details>

<details open>
<summary><strong>Classic Disk Space Analyzer, Context Menu Manager &amp; Local Accounts</strong></summary>

![Win32Bridge v3.0.0 Disk Space Analyzer](docs/screenshot-diskspace.png)

</details>

<details>
<summary><strong>Disk &amp; Network I/O Tweaks &amp; Win11 Annoyances Fixes (ucpd.sys, 24H2 SMB, Open File Warning)</strong></summary>

![Win32Bridge v3.0.0 Disk & Network I/O Tweaks](docs/screenshot-io.png)

![Win32Bridge v3.0.0 Win11 Annoyances & Fixes](docs/screenshot-fixes.png)

</details>

<details>
<summary><strong>Multi-Shell Bridge, Wi-Fi Manager &amp; UWP Bloat Cleaner</strong></summary>

![Win32Bridge Multi-Shell Companion Bridge](docs/screenshot-shells.png)

![Win32Bridge Wi-Fi Manager](docs/screenshot-wifi.png)

![Win32Bridge UWP Component Manager](docs/screenshot-uwp.png)

</details>

---

## Which Download Should I Pick?

Visit the [GitHub Releases](https://github.com/testednation/Win32Bridge/releases) page:

| File | Best For | Inside |
|---|---|---|
| **`Win32Bridge-v3.0.0-Setup.exe`** | **Most Windows 7–11 users** (recommended) | Auto-selects native 64-bit or 32-bit, Start Menu shortcuts, optional auto-tray & clean uninstaller |
| **`Win32Bridge-v3.0.0-win32-Setup.exe`** | **32-bit Windows** (or 32-bit install on 64-bit Windows) | WOW64-hardened 32-bit installer |
| **`Win32Bridge-v3.0.0-win64-portable.zip`** | Portable / USB drive (64-bit) | `Win32Bridge-v3.0.0-x64.exe` + `msdispatch-v3.0.0-x64.exe` |
| **`Win32Bridge-v3.0.0-win32-portable.zip`** | Portable / USB drive (32-bit) | `Win32Bridge-v3.0.0-x86.exe` + `msdispatch-v3.0.0-x86.exe` |
| **`Win32Bridge-v3.0.0-win32-xp-portable.zip`** | **Windows XP SP3 (32-bit, subsystem `5.01`)** | `Win32Bridge-v3.0.0-win32-xp.exe` + `msdispatch-v3.0.0-win32-xp.exe` (audited zero Vista+ static imports) |
| **`Win32Bridge-v3.0.0-win-msvc-*.zip`** | Native Visual Studio MSVC portable builds | Versioned `x64` / `x86` MSVC binaries |
| **`SHA256SUMS.txt`** | Checksum verification | SHA-256 hashes for all release files |

---

## Feature Highlights

### 1. Multi-Shell Companion Bridge (`--applet shells`)
Works with **any** alternative Windows shell — not just Open-Shell:
* **Auto-detects 9 shells**: **Open-Shell**, **ExplorerPatcher**, **StartAllBack**, **Start11**, **RetroBar**, **Windhawk**, **Cairo Desktop**, **bbLean / Blackbox**, and **LiteStep**.
* **Custom Shell `.exe`**: Browse and register any custom shell executable.
* Per-user `HKCU\...\Winlogon\Shell` switcher with **1-click Reset to `explorer.exe`** and a **Classic Desktop Profile** safety guard before disabling UWP `StartMenuExperienceHost`.

### 2. Settings, Flyouts, Power Tools & Inbox App Replacements (30 Tools)
* **System & Settings**: Wi-Fi Manager (WLANAPI + WPA2/WPA3 XML + Win11 Location fix + `netsh` fallback), WASAPI Sound & VU Peak Meter, Display Resolution/Hz/HDR/DPI/Night Light, Windows Update & Policy Controller (WUA COM + `TargetReleaseVersion` pin + pause + auto-reboot block), Privacy Permissions, Bluetooth & Apps + **Autoruns-Lite**, Default Apps Manager, Classic Tweaks + **Win11 Fixes** (`ucpd.sys`, 24H2 SMB, Open File Warning) + **Disk & Network I/O Tweaks**, UWP Bloat Manager.
* **Performance, Rescue & Flyouts**: **Performance, DNS, GPU/MPO & Power/SMART Center**, **Windows Rescue, Cache Cleaner & Automatic `.w32b` Rollback Snapshots**, Available Wi-Fi Networks, Quick Controls & Notification Log, 4-Mode Display Projection, **ScreenClip & GDI Annotator**, **Clipboard History**, **Virtual Desktops**, Emoji Picker.
* **Classic Built-in Apps & Power Tools**: **Classic Disk Space Analyzer**, **Right-Click Context Menu Manager**, **Classic Local Accounts & Auto-Login**, Windows Defender (WMI), Stopwatch/Timer/World Clock, Package Store (`winget`), WIC Native Photo Viewer, Safe Local & Fast NTFS MFT Search, **WAV Sound Recorder**, and **Webcam Snapshot**.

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
Win32Bridge.exe --simple                       :: Open Clean Beginner Simple Mode
Win32Bridge.exe --advanced                     :: Open Full Advanced Control Center (30 tools)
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
./scripts/build_all.sh v3.0.0           # Linux unit tests + Win64/Win32/WinXP SP3 builds + PE audit
./scripts/functional_test.sh v3.0.0     # Wine64 --self-test, --apply-profile, CLI & 22 live GUI smoke tests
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
