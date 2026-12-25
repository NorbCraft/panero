; SPDX-FileCopyrightText: 2026 Panero contributors
; SPDX-License-Identifier: GPL-2.0-or-later
;
; Panero Windows installer (D-020): Inno Setup 6, per user without
; administrator rights (%LOCALAPPDATA%\Programs\Panero), Start menu entries,
; optional desktop icon, "Open in Panero" in Explorer's menu for folders and drives
; (a tick), the tools under "Open with" (D-077, W10, W11), uninstaller. The AppId never changes, so a newer
; installer upgrades the same installation in place. Settings live in the
; user profile (%LOCALAPPDATA%\panerorc, ...), not in the program folder, so
; upgrades keep them; uninstalling leaves them too.
;
; Built by .github/workflows/windows.yml from the folder that package.sh makes:
;   ISCC.exe /DSourceDir=<dist>\panero-<ver>-windows-x64\Panero /DAppVersion=<ver>
;            /DNumericVersion=<x.y.z> /DOutputDir=<dist> dev\windows\panero.iss

#ifndef SourceDir
  #error SourceDir (the folder made by package.sh) must be given with /DSourceDir=...
#endif
#ifndef AppVersion
  #error AppVersion must be given with /DAppVersion=...
#endif
#ifndef NumericVersion
  #define NumericVersion "0.0.0"
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif

[Setup]
; fixed for every Panero release: upgrades find the existing installation
AppId={{57A1DB5D-E2D2-41F6-804E-6A302AA64E0D}
AppName=Panero
AppVersion={#AppVersion}
AppVerName=Panero {#AppVersion}
AppPublisher=Panero contributors
AppPublisherURL=https://github.com/NorbCraft/panero
AppSupportURL=https://github.com/NorbCraft/panero/issues
AppUpdatesURL=https://github.com/NorbCraft/panero/releases
AppComments=Twin-panel file manager, an independent fork of Krusader
VersionInfoVersion={#NumericVersion}
VersionInfoProductVersion={#NumericVersion}
VersionInfoProductTextVersion={#AppVersion}
; per user, no administrator rights: {autopf} = %LOCALAPPDATA%\Programs
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline
DefaultDirName={autopf}\Panero
DisableProgramGroupPage=yes
DisableDirPage=auto
UsePreviousAppDir=yes
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
MinVersion=10.0
OutputDir={#OutputDir}
OutputBaseFilename=panero-{#AppVersion}-windows-x64-setup
SetupIconFile=..\..\app\windows\panero.ico
UninstallDisplayIcon={app}\panero.exe
UninstallDisplayName=Panero
LicenseFile=..\..\LICENSES\GPL-2.0-or-later.txt
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
; a running Panero is closed for the upgrade (Restart Manager)
CloseApplications=yes
RestartApplications=no
; the tools are offered, nothing becomes the default: only the user can do that in Windows
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "explorermenu"; Description: """Open in Panero"" in Explorer's right-click menu for folders and drives"; GroupDescription: "Explorer:"

[Registry]
#include AddBackslash(OutputDir) + "filetypes.iss"
Root: HKA; Subkey: "Software\Classes\Directory\shell\Panero"; ValueType: string; ValueName: ""; ValueData: "Open in Panero"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Panero"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\panero.exe,0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\Panero\command"; ValueType: string; ValueName: ""; ValueData: """{app}\panero.exe"" ""%1"""; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Drive\shell\Panero"; ValueType: string; ValueName: ""; ValueData: "Open in Panero"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Drive\shell\Panero"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\panero.exe,0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Drive\shell\Panero\command"; ValueType: string; ValueName: ""; ValueData: """{app}\panero.exe"" ""%1"""; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Panero"; ValueType: string; ValueName: ""; ValueData: "Open in Panero"; Flags: uninsdeletekey; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Panero"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\panero.exe,0"; Tasks: explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Panero\command"; ValueType: string; ValueName: ""; ValueData: """{app}\panero.exe"" ""%V"""; Tasks: explorermenu
; the tick taken away in a later installation takes the entries away
Root: HKA; Subkey: "Software\Classes\Directory\shell\Panero"; ValueType: none; Flags: deletekey; Tasks: not explorermenu
Root: HKA; Subkey: "Software\Classes\Drive\shell\Panero"; ValueType: none; Flags: deletekey; Tasks: not explorermenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\Panero"; ValueType: none; Flags: deletekey; Tasks: not explorermenu

[InstallDelete]
; an upgrade replaces the program files completely (no stale plugins or DLLs);
; the settings are elsewhere and stay
Type: filesandordirs; Name: "{app}\plugins"
Type: filesandordirs; Name: "{app}\data"
Type: filesandordirs; Name: "{app}\share"
Type: filesandordirs; Name: "{app}\licenses"
Type: files; Name: "{app}\*.dll"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Panero"; Filename: "{app}\panero.exe"; WorkingDir: "{userdocs}"; Comment: "Twin-panel file manager"
; the same IDs as the tools' windows (app/Tools/panerotoolidentity.cpp)
Name: "{autoprograms}\Panero Photos"; Filename: "{app}\panero-photos.exe"; WorkingDir: "{userdocs}"; Comment: "Views, edits and prints photos"; AppUserModelID: "NorbCraft.Panero.Photos"
Name: "{autoprograms}\Panero PDF"; Filename: "{app}\panero-pdf.exe"; WorkingDir: "{userdocs}"; Comment: "Reads, prints and arranges PDF files"; AppUserModelID: "NorbCraft.Panero.PDF"
Name: "{autoprograms}\Panero Player"; Filename: "{app}\panero-player.exe"; WorkingDir: "{userdocs}"; Comment: "Plays videos and music"; AppUserModelID: "NorbCraft.Panero.Player"
Name: "{autoprograms}\Panero Text"; Filename: "{app}\panero-text.exe"; WorkingDir: "{userdocs}"; Comment: "Reads and edits text and Markdown files"; AppUserModelID: "NorbCraft.Panero.Text"
Name: "{autodesktop}\Panero"; Filename: "{app}\panero.exe"; WorkingDir: "{userdocs}"; Tasks: desktopicon

[Run]
Filename: "{app}\panero.exe"; Description: "{cm:LaunchProgram,Panero}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
Type: dirifempty; Name: "{app}"
