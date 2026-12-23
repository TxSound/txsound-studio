; Instalador de Windows de TxSound Studio (Inno Setup 6)
; Se compila en local con herramientas\compilar-studio.ps1 (o: iscc /DAppVersion=x.y.z installer\TxSoundStudio.iss)

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif

#define AppExe "TxSound Studio.exe"

[Setup]
AppId={{F9F692A8-B7B7-47CF-9838-DD5675A7934A}
AppName=TxSound Studio
AppVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
AppVerName=TxSound Studio {#AppVersion}
AppPublisher=TxSound
AppPublisherURL=https://txsound.es
DefaultDirName={commonpf64}\TxSound\Studio
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=Output
OutputBaseFilename=TxSound-Studio-Setup-{#AppVersion}
UninstallDisplayName=TxSound Studio
UninstallDisplayIcon={app}\{#AppExe}
WizardStyle=modern
SetupIconFile=..\common\Resources\logo\TxSound.ico
WizardImageFile=..\common\Resources\logo\asistente-164.bmp,..\common\Resources\logo\asistente-328.bmp
WizardSmallImageFile=..\common\Resources\logo\asistente-pequeno-*.bmp
Compression=lzma2
SolidCompression=yes
CloseApplications=yes
ChangesAssociations=yes

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
spanish.WelcomeLabel2=Se instalará TxSound Studio {#AppVersion}, el DAW gratuito de TxSound.%n%nLas sesiones se guardan en Documentos\TxSound Studio. Los plugins TxSound se instalan aparte (TxSound Hub).

[CustomMessages]
spanish.SesionStudio=Sesión de TxSound Studio
english.SesionStudio=TxSound Studio session

[Tasks]
Name: "escritorio"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[InstallDelete]
; Ejecutable de la 0.1.x, cuando se llamaba «TxSound Studio Edu»
Type: files; Name: "{app}\TxSound Studio Edu.exe"

[Files]
Source: "..\build\TxStudio_artefacts\Release\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "sesion.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENCIA-GPLv3.txt"; Flags: ignoreversion
; FFmpeg (video): sus DLL sin modificar y su aviso de licencia (LGPLv3)
Source: "..\build\TxStudio_artefacts\Release\avcodec-62.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\TxStudio_artefacts\Release\avformat-62.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\TxStudio_artefacts\Release\avutil-60.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\TxStudio_artefacts\Release\swresample-6.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\TxStudio_artefacts\Release\swscale-9.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENCIA-FFMPEG.txt"; DestDir: "{app}"; Flags: ignoreversion
; LibAAF (importar AAF): va dentro del programa, bajo la GPL
Source: "LICENCIA-LIBAAF.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\LEEME.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme
#ifdef AsioSdkDir
Source: "{#AsioSdkDir}\LICENSE.txt"; DestDir: "{app}"; DestName: "LICENCIA-ASIO-SDK.txt"; Flags: ignoreversion
#endif

; Sesiones (.txstudio): icono propio y doble clic para abrirlas
[Registry]
Root: HKLM; Subkey: "Software\Classes\.txstudio"; ValueType: string; ValueData: "TxSound.Studio.Sesion"; Flags: uninsdeletevalue uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\Classes\TxSound.Studio.Sesion"; ValueType: string; ValueData: "{cm:SesionStudio}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\TxSound.Studio.Sesion\DefaultIcon"; ValueType: string; ValueData: "{app}\sesion.ico"
Root: HKLM; Subkey: "Software\Classes\TxSound.Studio.Sesion\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""

[Icons]
Name: "{commonprograms}\TxSound Studio"; Filename: "{app}\{#AppExe}"
Name: "{commondesktop}\TxSound Studio"; Filename: "{app}\{#AppExe}"; Tasks: escritorio

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,TxSound Studio}"; Flags: nowait postinstall skipifsilent
