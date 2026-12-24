; Complemento de TxSound Studio: transcripcion en el propio equipo (Inno Setup 6)
; iscc /DWhisperDir=<carpeta con el programa, el modelo y las licencias> [/DVersion=x.y.z] installer\TxSoundStudioTranscripcion.iss
; Esa carpeta lleva: whisper-cli.exe y sus DLL (whisper.cpp v1.9.2, CUDA 12.4), ggml-large-v3-turbo-q5_0.bin,
; ggml-silero-v5.1.2.bin y los avisos de licencia. No van en el repositorio: ocupan 1,7 GB

#ifndef Version
  #define Version "1.0.0"
#endif

[Setup]
AppId={{5B0E9B0C-6B0D-4C0E-9C58-1B7B5C6A2D41}
AppName=Transcripción para TxSound Studio
AppVersion={#Version}
VersionInfoVersion={#Version}
AppVerName=Transcripción para TxSound Studio {#Version}
AppPublisher=TxSound
AppPublisherURL=https://txsound.es
DefaultDirName={commonpf64}\TxSound\Studio\Transcripcion
DisableDirPage=yes
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=Output
OutputBaseFilename=TxSound-Studio-Transcripcion-Setup-{#Version}
UninstallDisplayName=Transcripción para TxSound Studio
WizardStyle=modern
SetupIconFile=..\common\Resources\logo\TxSound.ico
WizardImageFile=..\common\Resources\logo\asistente-164.bmp,..\common\Resources\logo\asistente-328.bmp
WizardSmallImageFile=..\common\Resources\logo\asistente-pequeno-*.bmp
Compression=lzma2/fast
SolidCompression=no

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
spanish.WelcomeLabel2=Se instalará la transcripción para TxSound Studio (whisper.cpp).%n%nFunciona en este equipo, sin internet: con la tarjeta gráfica si es NVIDIA y, si no, con el procesador. Ocupa unos 1,7 GB.

[Files]
Source: "{#WhisperDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
