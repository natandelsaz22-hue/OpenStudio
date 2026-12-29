; Instalador de OpenStudio (Inno Setup, gratuito). Lo ejecuta la compilacion automatica.
#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#define BuildDir "..\build\src\app\OpenStudio_artefacts\Release"

[Setup]
AppId={{9254A96B-6732-450B-87F1-E5CF68477E04}
AppName=OpenStudio
AppVersion={#AppVersion}
AppPublisher=OpenStudio
DefaultDirName={autopf}\OpenStudio
DefaultGroupName=OpenStudio
DisableProgramGroupPage=yes
; Sin permisos de administrador: se instala para el usuario actual.
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.22000
LicenseFile=..\LICENSE
OutputDir=..\dist
OutputBaseFilename=OpenStudio-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\OpenStudio.exe

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#BuildDir}\OpenStudio.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENCIA.txt"
Source: "..\docs\TERCEROS.md"; DestDir: "{app}"

[Icons]
Name: "{group}\OpenStudio"; Filename: "{app}\OpenStudio.exe"
Name: "{autodesktop}\OpenStudio"; Filename: "{app}\OpenStudio.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\OpenStudio.exe"; Description: "{cm:LaunchProgram,OpenStudio}"; Flags: nowait postinstall skipifsilent
