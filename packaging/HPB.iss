; Inno Setup script for HPB — "Hairy Palantir Balls"
; Build the app first (cmake --build --preset windows-msvc), then run
; tools/make-installer.ps1 which invokes ISCC on this script.

#define AppVer "0.1.0"

[Setup]
AppName=HPB
AppVersion={#AppVer}
AppPublisher=HPB
DefaultDirName={autopf}\HPB
DefaultGroupName=HPB
UninstallDisplayName=HPB - Hairy Palantir Balls
UninstallDisplayIcon={app}\HPB.exe
; Paths below are relative to this project root:
SourceDir=..
OutputDir=dist
OutputBaseFilename=HPB-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern
DisableProgramGroupPage=yes

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional icons:"; Flags: unchecked

[Files]
; The Release output already contains HPB.exe + windeployqt Qt payload +
; OpenCV/ONNX-Runtime/DirectML DLLs + the models/ folder (post-build steps).
; Exclude debug DLLs and PDBs to keep the installer lean.
Source: "build\bin\Release\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion; Excludes: "*d.dll,*.pdb,*.ilk,*.exp,*.lib"

[Icons]
Name: "{group}\HPB"; Filename: "{app}\HPB.exe"
Name: "{group}\Uninstall HPB"; Filename: "{uninstallexe}"
Name: "{autodesktop}\HPB"; Filename: "{app}\HPB.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\HPB.exe"; Description: "Launch HPB"; Flags: nowait postinstall skipifsilent
