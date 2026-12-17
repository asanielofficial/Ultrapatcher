; Inno Setup script for Ultrapatcher. Built by CI:
;   ISCC /DAppVersion=0.10.0 /DBuildDir=<build/Ultrapatcher_artefacts/Release> /DOutDir=<folder> Ultrapatcher.iss
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef BuildDir
  #error BuildDir must point at the Release artefacts folder
#endif
#ifndef OutDir
  #define OutDir "."
#endif

[Setup]
AppId={{6B0B3A7E-4D61-4E43-9A0A-5C1D2E3F4A5B}
AppName=Ultrapatcher
AppVersion={#AppVersion}
AppPublisher=asanielofficial
AppPublisherURL=https://github.com/asanielofficial/Ultrapatcher
DefaultDirName={autopf}\Ultrapatcher
DefaultGroupName=Ultrapatcher
UninstallDisplayIcon={app}\Ultrapatcher.exe
OutputDir={#OutDir}
OutputBaseFilename=Ultrapatcher-Windows-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
; Lets the in-app updater run this silently: Ultrapatcher is closed, updated and started again.
CloseApplications=yes
RestartApplications=yes
WizardStyle=modern

[Components]
Name: "standalone"; Description: "Ultrapatcher application"; Types: full compact custom; Flags: fixed
Name: "vst3"; Description: "VST3 plugin (for your DAW)"; Types: full

[Files]
Source: "{#BuildDir}\Standalone\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: standalone
Source: "{#BuildDir}\VST3\Ultrapatcher.vst3\*"; DestDir: "{commoncf64}\VST3\Ultrapatcher.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Components: vst3

[Icons]
Name: "{group}\Ultrapatcher"; Filename: "{app}\Ultrapatcher.exe"
Name: "{group}\Uninstall Ultrapatcher"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Ultrapatcher.exe"; Description: "Start Ultrapatcher"; Flags: nowait postinstall skipifsilent
