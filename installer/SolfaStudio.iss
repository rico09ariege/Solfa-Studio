; Solfa Studio — installateur Windows (Inno Setup 6)
; Installe le logiciel autonome et le plugin VST3 aux emplacements standard.

#define AppName "Solfa Studio"
#define AppVersion "0.2.2"
#ifndef SourceDir
  #define SourceDir "..\build\SolfaStudio_artefacts\Release"
#endif

[Setup]
AppId={{7E3C5B1A-6F2D-4C8E-9A41-50FA5D7C2B19}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Solfa
AppPublisherURL=https://github.com/rico09ariege/Solfa-Studio
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputBaseFilename=SolfaStudio-{#AppVersion}-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
DisableProgramGroupPage=yes
UninstallDisplayName={#AppName}
LicenseFile=..\LICENSE
; Si REAPER (ou Solfa) utilise encore le plugin, l'installateur propose de le fermer
CloseApplications=yes
RestartApplications=no

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Installation complète"
Name: "custom"; Description: "Installation personnalisée"; Flags: iscustom

[Components]
Name: "app"; Description: "Logiciel autonome Solfa Studio"; Types: full custom
Name: "vst3"; Description: "Plugin VST3 (REAPER, Cubase, Ableton, FL Studio…)"; Types: full custom

[Files]
Source: "{#SourceDir}\Standalone\Solfa Studio.exe"; DestDir: "{app}"; Components: app; Flags: ignoreversion
Source: "{#SourceDir}\VST3\Solfa Studio.vst3\*"; DestDir: "{commoncf64}\VST3\Solfa Studio.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\Solfa Studio.exe"; Components: app
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\Solfa Studio.exe"; Components: app; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "Créer un raccourci sur le bureau"; Components: app

[Run]
Filename: "{app}\Solfa Studio.exe"; Description: "Lancer Solfa Studio"; Flags: nowait postinstall skipifsilent; Components: app
