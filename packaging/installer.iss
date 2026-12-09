; Windows installer for Cadenza (Inno Setup)
#define AppVersion GetEnv("CADENZA_VERSION")

[Setup]
AppId={{6C2B8E31-7A41-4F57-9B1E-CADE2A000001}
AppName=Cadenza
AppVersion={#AppVersion}
AppPublisher=SantaNarko
AppPublisherURL=https://github.com/SantaNarko/cadenza
DefaultDirName={autopf}\Cadenza
DefaultGroupName=Cadenza
UninstallDisplayIcon={app}\Cadenza.exe
OutputBaseFilename=Cadenza-Setup-{#AppVersion}-Windows
OutputDir=..\dist
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
LicenseFile=..\LICENSE
WizardStyle=modern
ChangesAssociations=yes

[Files]
Source: "..\build\Cadenza_artefacts\Release\Cadenza.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Cadenza"; Filename: "{app}\Cadenza.exe"
Name: "{autodesktop}\Cadenza"; Filename: "{app}\Cadenza.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Registry]
Root: HKA; Subkey: "Software\Classes\.cadenza"; ValueType: string; ValueName: ""; ValueData: "Cadenza.Song"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\Cadenza.Song"; ValueType: string; ValueName: ""; ValueData: "Cadenza Song"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Cadenza.Song\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\Cadenza.exe,0"
Root: HKA; Subkey: "Software\Classes\Cadenza.Song\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\Cadenza.exe"" ""%1"""

[Run]
Filename: "{app}\Cadenza.exe"; Description: "Start Cadenza"; Flags: nowait postinstall skipifsilent
