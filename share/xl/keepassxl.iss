; Windows installer. Built by .github/workflows/xl-windows.yml with
;   iscc /DVersion=1.0.0 /DSource=<installed files> /DOutput=<folder> keepassxl.iss

[Setup]
AppId={{6B0E3C1D-9C55-4F0B-8E0F-5D1B7C2A94E7}
AppName=KeePassXL
AppVersion={#Version}
AppPublisher=KeePassXL
AppPublisherURL=https://github.com/DevGn0m3/KeePassXL
AppSupportURL=https://github.com/DevGn0m3/KeePassXL/issues
DefaultDirName={autopf}\KeePassXL
DefaultGroupName=KeePassXL
DisableProgramGroupPage=yes
; Program Files, where other programs can't replace it. PeerGuard relies on that.
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
LicenseFile=..\..\LICENSE.GPL-3
SetupIconFile=..\windows\keepassxc.ico
UninstallDisplayIcon={app}\KeePassXL.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
ChangesAssociations=yes
CloseApplications=yes
OutputDir={#Output}
OutputBaseFilename=KeePassXL-{#Version}-windows-x64-setup

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked
Name: "associate"; Description: "{cm:AssocFileExtension,KeePassXL,.kdbx}"

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\KeePassXL"; Filename: "{app}\KeePassXL.exe"
Name: "{autodesktop}\KeePassXL"; Filename: "{app}\KeePassXL.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.kdbx\OpenWithProgids"; ValueType: string; ValueName: "KeePassXL.kdbx"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\KeePassXL.kdbx"; ValueType: string; ValueData: "KeePass Database"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\KeePassXL.kdbx\DefaultIcon"; ValueType: string; ValueData: "{app}\KeePassXL.exe,1"
Root: HKA; Subkey: "Software\Classes\KeePassXL.kdbx\shell\open\command"; ValueType: string; ValueData: """{app}\KeePassXL.exe"" ""%1"""
Root: HKA; Subkey: "Software\Classes\.kdbx"; ValueType: string; ValueData: "KeePassXL.kdbx"; Tasks: associate; Flags: uninsdeletevalue

[Run]
Filename: "{app}\KeePassXL.exe"; Description: "{cm:LaunchProgram,KeePassXL}"; Flags: nowait postinstall skipifsilent runasoriginaluser

[UninstallRun]
Filename: "{sys}\taskkill.exe"; Parameters: "/F /IM keepassxl-proxy.exe"; Flags: runhidden; RunOnceId: "proxy"
