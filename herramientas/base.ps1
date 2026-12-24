# Carpeta base de TxSound: donde estan los repositorios, Instaladores, Logs y las dependencias (ffmpeg-lgpl, asiosdk...).
# Se cambia en un solo sitio: la variable de entorno TXSOUND_BASE. Sin ella, es la carpeta de mas arriba que contiene
# «Instaladores»; y si no hay ninguna, la que contiene el repositorio. Asi se puede mover todo de disco sin tocar nada.
#   . (Join-Path $PSScriptRoot "base.ps1")      deja la ruta en $TxBase
$TxBase = $env:TXSOUND_BASE
if (-not $TxBase) {
    for ($d = Split-Path $PSScriptRoot -Parent; $d; $d = Split-Path $d -Parent) {
        if (Test-Path (Join-Path $d "Instaladores")) { $TxBase = $d; break }
    }
}
if (-not $TxBase) { $TxBase = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent }
$TxBase = $TxBase.TrimEnd('\', '/')
