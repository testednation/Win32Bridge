; Win32Bridge Unified Inno Setup Installer (Win64 + Win32)
; Compiles on Windows via: iscc /DMyAppVersion=1.1.0 installer\Win32Bridge.iss

#ifndef MyAppVersion
  #define MyAppVersion "2.1.0"
#endif
#ifndef StageX64
  #define StageX64 "..\stage-installer\x64"
#endif
#ifndef StageX86
  #define StageX86 "..\stage-installer\x86"
#endif
#ifndef OutputDirPath
  #define OutputDirPath "..\dist"
#endif

[Setup]
AppId={{8D6B4F7A-9C3E-4C12-9F5B-2A7E1C4D8B90}
AppName=Win32Bridge
AppVersion={#MyAppVersion}
AppVerName=Win32Bridge {#MyAppVersion}
AppPublisher=testednation
AppPublisherURL=https://github.com/testednation/Win32Bridge
AppSupportURL=https://github.com/testednation/Win32Bridge/issues
AppUpdatesURL=https://github.com/testednation/Win32Bridge/releases
DefaultDirName={autopf}\Win32Bridge
DefaultGroupName=Win32Bridge
AllowNoIcons=yes
LicenseFile=..\LICENSE
SetupIconFile=..\resources\win32bridge.ico
OutputDir={#OutputDirPath}
OutputBaseFilename=Win32Bridge-v{#MyAppVersion}-Setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible x86compatible
ArchitecturesInstallIn64BitMode=x64compatible
CloseApplications=force
UninstallDisplayIcon={app}\Win32Bridge.exe

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "registerprotocols"; Description: "Register Win32Bridge HKCU protocol handlers (ms-settings:, flyouts, inbox apps, Edge redirect)"; GroupDescription: "Windows Integration:"
Name: "starttray"; Description: "Start Win32Bridge Taskbar Tray Companion automatically at Windows login"; GroupDescription: "Windows Integration:"
Name: "desktopicon"; Description: "Create a &Desktop shortcut for Win32Bridge Control Center"; GroupDescription: "Shortcuts:"; Flags: unchecked

[Files]
; 64-bit native binaries on 64-bit Windows
Source: "{#StageX64}\msdispatch.exe"; DestDir: "{app}"; Flags: ignoreversion; Check: Is64BitInstallMode
Source: "{#StageX64}\Win32Bridge.exe"; DestDir: "{app}"; Flags: ignoreversion; Check: Is64BitInstallMode
; 32-bit native binaries on 32-bit Windows
Source: "{#StageX86}\msdispatch.exe"; DestDir: "{app}"; Flags: ignoreversion; Check: not Is64BitInstallMode
Source: "{#StageX86}\Win32Bridge.exe"; DestDir: "{app}"; Flags: ignoreversion; Check: not Is64BitInstallMode
; Documentation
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
