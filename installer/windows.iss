#define Rel "..\build\Muwazzi_artefacts\Release"
[Setup]
AppId=ScoreConductorApp
AppName=Score Conductor
AppVersion=4.1.0
DefaultDirName={autopf}\Score Conductor
DefaultGroupName=Score Conductor
OutputDir=..\dist
OutputBaseFilename=ScoreConductor-Setup-Windows
SetupIconFile=..\Resources\icon.ico
UninstallDisplayIcon={app}\Score Conductor.exe
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
[Types]
Name: "full"; Description: "Desktop app and VST3 plug-in"
Name: "custom"; Description: "Choose what to install"; Flags: iscustom
[Components]
Name: "app"; Description: "Desktop (standalone) application"; Types: full custom
Name: "vst3"; Description: "VST3 plug-in (Cubase, Studio One, ...)"; Types: full custom
[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Components: app
[Files]
Source: "{#Rel}\Standalone\*"; DestDir: "{app}"; Components: app; Flags: ignoreversion recursesubdirs
Source: "{#Rel}\VST3\Score Conductor.vst3\*"; DestDir: "{commoncf64}\VST3\Score Conductor.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
[Icons]
Name: "{group}\Score Conductor"; Filename: "{app}\Score Conductor.exe"; Components: app
Name: "{autodesktop}\Score Conductor"; Filename: "{app}\Score Conductor.exe"; Tasks: desktopicon
