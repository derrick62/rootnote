; Rootnote Player — Inno Setup installer script (Windows x64)
; Build with: iscc /DAppVersion=0.2.0 /DStageDir=..\dist\rootnote-win64 packaging\windows\rootnote.iss

#ifndef AppVersion
  #define AppVersion "0.2.0"
#endif
#ifndef StageDir
  #define StageDir "..\..\dist\rootnote-win64"
#endif

[Setup]
AppId={{7E8F3A4C-91C2-4D5F-A82E-9F1B6D0C2E41}
AppName=Rootnote Player
AppVersion={#AppVersion}
AppVerName=Rootnote Player {#AppVersion}
AppPublisher=Derrick Bwalya
AppPublisherURL=https://github.com/derrick62/rootnote
AppSupportURL=https://github.com/derrick62/rootnote/issues
DefaultDirName={autopf}\Rootnote
DefaultGroupName=Rootnote
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\..\dist
OutputBaseFilename=rootnote_{#AppVersion}_win64_setup
SetupIconFile=rootnote.ico
UninstallDisplayIcon={app}\rootnote.exe
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "associate"; Description: "Register Rootnote as an audio player for MP3, FLAC, OGG, WAV, M4A, AAC, and M3U"; GroupDescription: "File associations:"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Rootnote Player"; Filename: "{app}\rootnote.exe"
Name: "{group}\Uninstall Rootnote"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Rootnote Player"; Filename: "{app}\rootnote.exe"; Tasks: desktopicon

[Registry]
; Register application capabilities and per-user audio file associations
Root: HKA; Subkey: "Software\Classes\Rootnote.Audio"; ValueType: string; ValueName: ""; ValueData: "Rootnote Audio File"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Rootnote.Audio\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\rootnote.exe,0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\Rootnote.Audio\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\rootnote.exe"" ""%1"""; Tasks: associate

Root: HKA; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.opus\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.aac\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m3u\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.m3u8\OpenWithProgids"; ValueType: string; ValueName: "Rootnote.Audio"; ValueData: ""; Flags: uninsdeletevalue; Tasks: associate

[Run]
Filename: "{app}\rootnote.exe"; Description: "{cm:LaunchProgram,Rootnote Player}"; Flags: nowait postinstall skipifsilent
