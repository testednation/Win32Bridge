#include "w32b/shells.h"
#include "w32b/uri.h"

namespace w32b {

const char* shell_category_name(ShellCategory cat) {
    switch (cat) {
        case ShellCategory::StartMenuAndTaskbar:  return "Start Menu / Taskbar";
        case ShellCategory::FullShellReplacement: return "Full Desktop Shell";
    }
    return "Shell";
}

const std::vector<ShellEntry>& known_shells() {
    static const std::vector<ShellEntry> kShells = {
        {"openshell", "Open-Shell / Classic Shell", ShellCategory::StartMenuAndTaskbar,
         "StartMenu.exe",
         "%ProgramFiles%\\Open-Shell\\StartMenu.exe",
         "%ProgramFiles%\\Classic Shell\\ClassicStartMenu.exe",
         "-settings",
         "https://github.com/Open-Shell/Open-Shell-Menu",
         "Classic Win95/XP/Win7 Start Menu & Explorer toolbar replacement."},

        {"explorerpatcher", "ExplorerPatcher", ShellCategory::StartMenuAndTaskbar,
         "explorer.exe",
         "%ProgramFiles%\\ExplorerPatcher\\ep_gui.dll",
         "%SystemRoot%\\dxgi.dll",
         "",
         "https://github.com/valinet/ExplorerPatcher",
         "Restores the Win10 taskbar, classic Alt+Tab, and Win7/10 shell behaviors on Win11."},

        {"startallback", "StartAllBack / StartIsBack", ShellCategory::StartMenuAndTaskbar,
         "StartAllBackCfg.exe",
         "%LocalAppData%\\StartAllBack\\StartAllBackCfg.exe",
         "%ProgramFiles%\\StartAllBack\\StartAllBackCfg.exe",
         "",
         "https://www.startallback.com",
         "Classic Win7/10 taskbar, Start Menu, and Explorer chrome restoration for Win11."},

        {"start11", "Stardock Start11", ShellCategory::StartMenuAndTaskbar,
         "Start11Config.exe",
         "%ProgramFiles(x86)%\\Stardock\\Start11\\Start11Config.exe",
         "%ProgramFiles%\\Stardock\\Start11\\Start11Config.exe",
         "",
         "https://www.stardock.com/products/start11",
         "Customizable Win7/10/Modern Start Menu and taskbar enhancement."},

        {"retrobar", "RetroBar", ShellCategory::StartMenuAndTaskbar,
         "RetroBar.exe",
         "%LocalAppData%\\RetroBar\\RetroBar.exe",
         "%ProgramFiles%\\RetroBar\\RetroBar.exe",
         "",
         "https://github.com/dremin/RetroBar",
         "Open-source classic Windows 95, 98, ME, 2000, XP, and Vista taskbar replacement."},

        {"windhawk", "Windhawk (Taskbar / Start Mods)", ShellCategory::StartMenuAndTaskbar,
         "windhawk.exe",
         "%ProgramFiles%\\Windhawk\\windhawk.exe",
         "%ProgramFiles(x86)%\\Windhawk\\windhawk.exe",
         "",
         "https://windhawk.net",
         "Modular Windows customization marketplace for taskbar, Start Menu, and Explorer mods."},

        {"cairo", "Cairo Desktop Environment", ShellCategory::FullShellReplacement,
         "CairoDesktop.exe",
         "%ProgramFiles%\\Cairo Shell\\CairoDesktop.exe",
         "%ProgramFiles(x86)%\\Cairo Shell\\CairoDesktop.exe",
         "",
         "https://cairoshell.com",
         "Complete customizable desktop shell replacement with dynamic menus and app grabber."},

        {"blackbox", "bbLean / Blackbox for Windows", ShellCategory::FullShellReplacement,
         "blackbox.exe",
         "%SystemDrive%\\bbLean\\blackbox.exe",
         "%ProgramFiles%\\bbLean\\blackbox.exe",
         "",
         "https://bb4win.sourceforge.net",
         "Ultra-lightweight minimalist Win32 desktop shell replacement (< 2 MB RAM)."},

        {"litestep", "LiteStep / Custom Win32 Shell", ShellCategory::FullShellReplacement,
         "litestep.exe",
         "%SystemDrive%\\LiteStep\\litestep.exe",
         "%ProgramFiles%\\LiteStep\\litestep.exe",
         "",
         "https://litestep.net",
         "Scriptable classic Win32 shell replacement — or pick ANY custom shell executable below."},
    };
    return kShells;
}

const ShellEntry* find_shell_by_id(const std::string& id) {
    std::string low = to_lower_ascii(id);
    for (const auto& s : known_shells()) {
        if (low == s.id) return &s;
    }
    return nullptr;
}

} // namespace w32b
