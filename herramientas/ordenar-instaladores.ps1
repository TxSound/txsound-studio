# Ordena <base>\Instaladores: una carpeta por producto con su ultima version, y las demas en "anteriores".
#   powershell -ExecutionPolicy Bypass -File herramientas\ordenar-instaladores.ps1 [-Simular]
# Se puede repetir cuando se quiera. Solo mueve; un archivo repetido se quita si es identico (SHA-256) al que ya esta.
# Cada movimiento queda en <base>\Logs\ordenar-instaladores.csv. <base>: ver base.ps1 (variable TXSOUND_BASE).
# La app TxSound Licencias no se mueve: va siempre y solo en Instaladores\licencias.
param([string]$Instaladores = "", [string]$Logs = "", [switch]$Simular)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "base.ps1")
if (-not $Instaladores) { $Instaladores = Join-Path $TxBase "Instaladores" }
if (-not $Logs) { $Logs = Join-Path $TxBase "Logs" }
$carpetas = @{
    "Studio" = "studio"; "Studio-Transcripcion" = "studio"; "Connect" = "connect"; "Hub" = "hub"; "Channel-Strip" = "channel-strip"; "Modulos" = "modulos"; "FX" = "fx"
    "Ducker" = "ducker"; "DeNoise" = "denoise"; "Trigger" = "trigger"; "Pitch" = "pitch"; "Smooth" = "smooth"
    "Medidor-Entrega" = "medidor-entrega"; "EQ-Grafica" = "eq-grafica"; "EQ-Cloner" = "eq-cloner"; "Rack" = "rack"; "Masterizador" = "masterizador"
}
# Con .NET y no con Get-FileHash, que falta en algunas consolas
function Huella([string]$ruta) {
    $s = [IO.File]::OpenRead($ruta)
    try { [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($s)) } finally { $s.Dispose() }
}
$registro = Join-Path $Logs "ordenar-instaladores.csv"
if (-not $Simular) { New-Item -ItemType Directory -Force -Path $Logs | Out-Null }
$todos = foreach ($f in Get-ChildItem $Instaladores -Recurse -File -Filter *.exe) {
    if ($f.Name -eq "TxSound Licencias.exe") { continue }
    if ($f.Name -notmatch '^TxSound-(.+?)(-Pro)?-Setup-(\d+\.\d+\.\d+)\.exe$' -or -not $carpetas.ContainsKey($Matches[1])) {
        Write-Host "Sin producto conocido, se queda donde esta: $($f.FullName)" -ForegroundColor Yellow; continue
    }
    [pscustomobject]@{ Archivo = $f; Nombre = $Matches[1]; Producto = $carpetas[$Matches[1]]; Edicion = "$($Matches[2])"; Version = [version]$Matches[3] }
}
$hechos = @()
# La ultima version, de cada instalador por separado: EDU y Pro pueden no ir a la par, ni Studio y su complemento
foreach ($g in $todos | Group-Object Nombre, Edicion) {
    $ultima = ($g.Group | Sort-Object Version | Select-Object -Last 1).Version
    foreach ($x in $g.Group) {
        $dir = Join-Path $Instaladores $x.Producto
        if ($x.Version -ne $ultima) { $dir = Join-Path $dir "anteriores" }
        $destino = Join-Path $dir $x.Archivo.Name
        $origen = $x.Archivo.FullName
        if ($origen -eq $destino) { continue }
        $que = "mover"
        if (Test-Path $destino) {
            if ((Huella $origen) -eq (Huella $destino)) { $que = "quitar repetido" }
            else { Write-Host "Mismo nombre y distinto contenido, no se toca: $origen" -ForegroundColor Red; continue }
        }
        if (-not $Simular) {
            if ($que -eq "mover") { New-Item -ItemType Directory -Force -Path $dir | Out-Null; Move-Item -LiteralPath $origen -Destination $destino }
            else { Remove-Item -LiteralPath $origen }
        }
        $hecho = [pscustomobject]@{ Fecha = (Get-Date -Format "yyyy-MM-dd HH:mm:ss"); Que = $que; Origen = $origen; Destino = $destino }
        $hechos += $hecho
        if (-not $Simular) { $hecho | Export-Csv -NoTypeInformation -Append -Encoding UTF8 $registro }
    }
}
if (-not $Simular) {
    # Las carpetas por tanda se quitan solo si han quedado vacias
    $validas = @($carpetas.Values) + "licencias"
    Get-ChildItem $Instaladores -Directory | Where-Object { $_.Name -notin $validas -and -not (Get-ChildItem $_.FullName -Recurse -Force -File) } | Remove-Item -Recurse
}
$hechos | Group-Object Que | ForEach-Object { Write-Host "$($_.Name): $($_.Count)" }
if (-not $hechos) { Write-Host "Ya estaba ordenado" }
