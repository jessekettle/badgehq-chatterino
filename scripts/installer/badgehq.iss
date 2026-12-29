; built by build.ps1, which passes AppVersion, Source and Output

[Setup]
AppId={{6E0F5A1B-3C5D-4B52-9D0E-7B1B6A3C9F41}
AppName=BadgeHQ Chatterino
AppVersion={#AppVersion}
AppVerName=BadgeHQ Chatterino {#AppVersion}
AppPublisher=BadgeHQ
AppPublisherURL=https://www.badgehq.xyz
AppSupportURL=https://github.com/jessekettle/badgehq-chatterino/issues
VersionInfoVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\BadgeHQ Chatterino
DefaultGroupName=BadgeHQ Chatterino
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
SetupIconFile=..\..\resources\icon.ico
UninstallDisplayIcon={app}\BadgeHQChatterino.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
OutputDir={#Output}
OutputBaseFilename=BadgeHQChatterino-{#AppVersion}-setup

[Tasks]
Name: desktopicon; Description: "Put a shortcut on the desktop"

[Files]
Source: "{#Source}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\BadgeHQ Chatterino"; Filename: "{app}\BadgeHQChatterino.exe"; AppUserModelID: "BadgeHQ.Chatterino"
Name: "{autodesktop}\BadgeHQ Chatterino"; Filename: "{app}\BadgeHQChatterino.exe"; AppUserModelID: "BadgeHQ.Chatterino"; Tasks: desktopicon

[Run]
Filename: "{app}\BadgeHQChatterino.exe"; Description: "Open BadgeHQ Chatterino"; Flags: nowait postinstall skipifsilent
