# Compila TxSound Studio en este PC (CMake + Visual Studio 2022 + SDK de ASIO) y crea su instalador (Inno Setup 6).
# No usa GitHub Actions. Uso (PowerShell normal):
#   powershell -ExecutionPolicy Bypass -File herramientas\compilar-studio.ps1
# Parametros opcionales:
#   -AsioSdk <carpeta>        SDK de ASIO (por defecto <base>\asiosdk; si falta, se descarga la copia fijada)
#   -FFmpeg <carpeta>         FFmpeg LGPL compartido (por defecto <base>\ffmpeg-lgpl; si falta, se descarga el fijado)
#   -Instaladores <carpeta>   salida del instalador (por defecto <base>\Instaladores\studio)
# <base> es la carpeta de TxSound: ver base.ps1 (variable TXSOUND_BASE)
#   -SoloInstalador           no compila: solo regenera el instalador con lo ya compilado
param(
    [string]$AsioSdk = "",
    [string]$FFmpeg = "",
    [string]$Instaladores = "",
    [string]$Logs = "",
    [int]$Paralelo = 4,
    [switch]$SoloInstalador
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "base.ps1")
if (-not $AsioSdk) { $AsioSdk = Join-Path $TxBase "asiosdk" }
if (-not $FFmpeg) { $FFmpeg = Join-Path $TxBase "ffmpeg-lgpl" }
$ordenar = -not $Instaladores
if ($ordenar) { $Instaladores = Join-Path $TxBase "Instaladores\studio" }
if (-not $Logs) { $Logs = Join-Path $TxBase "Logs" }
$repo = Split-Path $PSScriptRoot -Parent
New-Item -ItemType Directory -Force -Path $Instaladores, $Logs | Out-Null

# Version: la de project() en CMakeLists.txt
$version = (Select-String -Path (Join-Path $repo "CMakeLists.txt") -Pattern 'project\(TxSoundStudio VERSION ([0-9.]+)').Matches[0].Groups[1].Value
Write-Host "TxSound Studio $version" -ForegroundColor Cyan

# SDK de ASIO de Steinberg 2.3.4 (GPLv3), copia en GitHub con commit fijado
if (-not (Test-Path (Join-Path $AsioSdk "common\iasiodrv.h"))) {
    git clone --quiet https://github.com/jcelerier/asio-2 $AsioSdk
    git -C $AsioSdk checkout --quiet 1bc070d1c7b8f0bf92f9d3b7c72e5880a7dcffdb
    if (-not (Test-Path (Join-Path $AsioSdk "common\iasiodrv.h"))) { throw "No se ha podido preparar el SDK de ASIO" }
}

# FFmpeg: compilacion LGPL compartida de BtbN (la que enlaza ffmpeg.org), version y SHA-256 fijadas. Nunca la GPL.
$ffNombre = "ffmpeg-n8.1.3-1018-g945159fc5b-win64-lgpl-shared-8.1"
$ffSha = "ee25bbe9f737686b2184ff119cada3f3db3371e73d9a5839c63feaee84537d4e"
$ffDir = Join-Path $FFmpeg "x\$ffNombre"
if (-not (Test-Path (Join-Path $ffDir "include\libavformat\avformat.h"))) {
    New-Item -ItemType Directory -Force -Path (Join-Path $FFmpeg "x") | Out-Null
    $ffZip = Join-Path $FFmpeg "$ffNombre.zip"
    if (-not (Test-Path $ffZip)) {
        [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = "SilentlyContinue"
        Invoke-WebRequest -UseBasicParsing "https://github.com/BtbN/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45/$ffNombre.zip" -OutFile $ffZip
    }
    # Con .NET y no con Get-FileHash, que falta en algunas consolas
    $flujo = [IO.File]::OpenRead($ffZip)
    try { $huella = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($flujo)).Replace("-", "") } finally { $flujo.Dispose() }
    if ($huella -ne $ffSha) { throw "El FFmpeg descargado no es el fijado: $ffZip" }
    Expand-Archive $ffZip (Join-Path $FFmpeg "x")
}

if (-not $SoloInstalador) {
    $log = Join-Path $Logs "txsound-studio-build.log"
    $build = Join-Path $repo "build"
    # JUCE compila con /MP: sin esto, cada proyecto lanza tantos compiladores como nucleos y puede dejar sin memoria al PC
    $env:_CL_ = "/MP$Paralelo"
    cmake -S $repo -B $build -G "Visual Studio 17 2022" -A x64 ("-DASIO_SDK_DIR=" + ($AsioSdk -replace '\\', '/')) ("-DTXSTUDIO_FFMPEG_DIR=" + ($ffDir -replace '\\', '/')) 2>&1 | Tee-Object -FilePath $log
    if ($LASTEXITCODE -ne 0) { throw "Fallo al configurar (ver $log)" }
    cmake --build $build --config Release --target TxStudio --parallel $Paralelo 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE -ne 0) { throw "Fallo al compilar (ver $log)" }
}

# El .exe tiene que llevar la misma version que el instalador
$exe = Join-Path $repo "build\TxStudio_artefacts\Release\TxSound Studio.exe"
$versionExe = (Get-Item $exe).VersionInfo.FileVersion
if ($versionExe -ne $version) { throw "TxSound Studio.exe lleva la version $versionExe y deberia ser la $version" }

$iscc = @((Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"), (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe")) |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "No se encuentra ISCC.exe de Inno Setup 6" }
$iss = Join-Path $repo "installer\TxSoundStudio.iss"
& $iscc ("/O" + $Instaladores) ("/DAppVersion=" + $version) ("/DAsioSdkDir=" + $AsioSdk) $iss 2>&1 |
    Tee-Object -FilePath (Join-Path $Logs "txsound-studio-iscc.log")
if ($LASTEXITCODE -ne 0) { throw "Fallo al crear el instalador" }
Get-Item (Join-Path $Instaladores "TxSound-Studio-Setup-$version.exe") | Select-Object FullName, @{n = "MB"; e = { [math]::Round($_.Length / 1MB, 1) } }

# Las versiones anteriores, a su subcarpeta
if ($ordenar) { & (Join-Path $PSScriptRoot "ordenar-instaladores.ps1") }
