#ifndef MyVersion
  #define MyVersion "0.2.2"
#endif
#ifndef StageDir
  #error StageDir is required
#endif
#ifndef OutputDir
  #error OutputDir is required
#endif

[Setup]
AppId=io.github.alttrans
AppName=Alt-Trans
AppVersion={#MyVersion}
AppPublisher=Alt-Trans contributors
AppPublisherURL=https://github.com/kamjin3086/alt-trans
AppUpdatesURL=https://github.com/kamjin3086/alt-trans/releases/latest
DefaultDirName={localappdata}\Programs\Alt-Trans
DefaultGroupName=Alt-Trans
UninstallDisplayIcon={app}\alt-trans.exe
OutputBaseFilename=Alt-Trans-{#MyVersion}-Windows-x64-Setup
OutputDir={#OutputDir}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=lowest
WizardStyle=modern
Compression=lzma2
SolidCompression=yes
CloseApplications=yes
RestartApplications=no

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Alt-Trans"; Filename: "{app}\alt-trans.exe"

[Run]
Filename: "{app}\alt-trans.exe"; Description: "Launch Alt-Trans"; Flags: nowait postinstall skipifsilent
