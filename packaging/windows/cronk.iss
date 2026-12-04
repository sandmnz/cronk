; Instalador de Cronk para Windows (Inno Setup 6).
; Uso: iscc /DAppVersion=1.2.3 /DSourceDir=..\..\dist\cronk /DOutputDir=..\..\dist cronk.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\cronk"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{6C7E2A51-0C3B-4E8B-9C55-43726F6E6B31}
AppName=Cronk
AppVersion={#AppVersion}
AppPublisher=Cronk
DefaultDirName={autopf}\Cronk
DefaultGroupName=Cronk
DisableProgramGroupPage=yes
OutputDir={#OutputDir}
OutputBaseFilename=cronk-{#AppVersion}-windows-x64-setup
SetupIconFile=cronk.ico
UninstallDisplayIcon={app}\bin\cronk.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
ChangesAssociations=yes

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "assoc"; Description: "Abrir los archivos .crnk con Cronk"; GroupDescription: "Asociaciones:"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\Cronk"; Filename: "{app}\bin\cronk.exe"
Name: "{autodesktop}\Cronk"; Filename: "{app}\bin\cronk.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.crnk"; ValueType: string; ValueName: ""; ValueData: "Cronk.Cifrado"; Flags: uninsdeletevalue; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Cronk.Cifrado"; ValueType: string; ValueName: ""; ValueData: "Archivo cifrado con Cronk"; Flags: uninsdeletekey; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Cronk.Cifrado\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\cronk.exe,0"; Tasks: assoc
Root: HKA; Subkey: "Software\Classes\Cronk.Cifrado\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\cronk.exe"" ""%1"""; Tasks: assoc

[Run]
Filename: "{app}\bin\cronk.exe"; Description: "{cm:LaunchProgram,Cronk}"; Flags: nowait postinstall skipifsilent
