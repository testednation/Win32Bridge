; Win32Bridge Standalone 32-bit (x86) Inno Setup Installer
; Installs native 32-bit binaries on both 32-bit Windows (Win7/8/8.1/10 x86) and 64-bit Windows (WOW64)
; Compiles on Windows via: iscc /DMyAppVersion=1.3.1 installer\Win32Bridge-win32.iss

#ifndef MyAppVersion
  #define MyAppVersion "2.4.0"
#endif
#ifndef StageX86
  #define StageX86 "..\stage-installer\x86"
#endif
#ifndef OutputDirPath
  #define OutputDirPath "..\dist"
#endif

[Setup]
AppId={{8D6B4F7A-9C3E-4C12-9F5B-2A7E1C4D8B90}
AppName=Win32Bridge (32-bit)
AppVersion={#MyAppVersion}
AppVerName=Win32Bridge {#MyAppVersion} (32-bit x86)
AppPublisher=testednation
AppPublisherURL=https://github.com/testednation/Win32Bridge
AppSupportURL=https://github.com/testednation/Win32Bridge/issues
AppUpdatesURL=https://github.com/testednation/Win32Bridge/releases
DefaultDirName={autopf32}\Win32Bridge
DefaultGroupName=Win32Bridge
AllowNoIcons=yes
LicenseFile=..\LICENSE
SetupIconFile=..\resources\win32bridge.ico
OutputDir={#OutputDirPath}
OutputBaseFilename=Win32Bridge-v{#MyAppVersion}-win32-Setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x86compatible x64compatible
CloseApplications=force
UninstallDisplayIcon={app}\Win32Bridge.exe

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "registerprotocols"; Description: "Register Win32Bridge HKCU protocol handlers (ms-settings:, flyouts, inbox apps, Edge redirect)"; GroupDescription: "Windows Integration:"
Name: "starttray"; Description: "Start Win32Bridge Taskbar Tray Companion automatically at Windows login"; GroupDescription: "Windows Integration:"
Name: "desktopicon"; Description: "Create a &Desktop shortcut for Win32Bridge Control Center"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
Source: "{#StageX86}\msdispatch.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageX86}\Win32Bridge.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Win32Bridge Control Center"; Filename: "{app}\Win32Bridge.exe"
Name: "{group}\Win32Bridge Taskbar Tray Companion"; Filename: "{app}\Win32Bridge.exe"; Parameters: "--tray"
Name: "{group}\Win32Bridge Classic Tweaks & Multi-Shell Bridge"; Filename: "{app}\Win32Bridge.exe"; Parameters: "--applet shells"
Name: "{group}\Win32Bridge UWP Manager (Rename, Disable, Remove)"; Filename: "{app}\Win32Bridge.exe"; Parameters: "--applet uwp"
Name: "{group}\Uninstall Win32Bridge"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Win32Bridge"; Filename: "{app}\Win32Bridge.exe"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Win32BridgeTray"; ValueData: """{app}\Win32Bridge.exe"" --tray"; Flags: uninsdeletevalue; Tasks: starttray

[Run]
Filename: "{app}\msdispatch.exe"; Parameters: "--install"; StatusMsg: "Registering Win32Bridge ms-* protocol handlers..."; Flags: runhidden waituntilterminated; Tasks: registerprotocols
Filename: "{app}\Win32Bridge.exe"; Parameters: "--tray"; Description: "Launch Win32Bridge Taskbar Tray Companion"; Flags: nowait postinstall skipifsilent; Tasks: starttray
Filename: "{app}\Win32Bridge.exe"; Description: "Open Win32Bridge Control Center"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\msdispatch.exe"; Parameters: "--uninstall"; RunOnceId: "RestoreMsProtocols"; Flags: runhidden waituntilterminated
