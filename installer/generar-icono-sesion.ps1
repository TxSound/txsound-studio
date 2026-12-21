# Genera installer\sesion.ico: el icono de las sesiones de TxSound Studio (.txstudio) en el Explorador.
#   powershell -ExecutionPolicy Bypass -File installer\generar-icono-sesion.ps1 [-Muestra archivo.png]
param([string]$Muestra = '')
Add-Type -AssemblyName System.Drawing
$d = $PSScriptRoot; $logos = "$d\..\common\Resources\logo"
$blanco = [Drawing.Image]::FromFile("$logos\TxSound-logo-blanco-2048.png")
$oscuro = [Drawing.Color]::FromArgb(255, 0x14, 0x17, 0x1b)
$cian = [Drawing.Color]::FromArgb(255, 0x35, 0xc4, 0xe8)
$circulo = New-Object Drawing.RectangleF 181, 171, 1700, 1700
$faders = New-Object Drawing.RectangleF 780, 406, 488, 488        # solo el simbolo (tamanos pequenos)
$pistas = @(0xe0524f, 0xe8c547, 0x4caf6a, 0x3fb8d8)

# Hoja con la esquina doblada. Grande: logo y cuatro pistas con sus clips. Pequena: hoja con el simbolo
function Icono([int]$n) {
    $b = New-Object Drawing.Bitmap $n, $n, 'Format32bppArgb'
    $g = [Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.SmoothingMode = 'AntiAlias'
    $u = $n / 256.0; $x0 = 34 * $u; $x1 = 222 * $u; $y0 = 6 * $u; $y1 = 250 * $u; $p = 54 * $u
    $hoja = New-Object Drawing.Drawing2D.GraphicsPath
    $hoja.AddPolygon([Drawing.PointF[]]@((New-Object Drawing.PointF $x0, $y0), (New-Object Drawing.PointF ($x1 - $p), $y0), (New-Object Drawing.PointF $x1, ($y0 + $p)),
                                         (New-Object Drawing.PointF $x1, $y1), (New-Object Drawing.PointF $x0, $y1)))
    $g.FillPath((New-Object Drawing.SolidBrush $oscuro), $hoja)
    $g.DrawPath((New-Object Drawing.Pen ([Drawing.Color]::FromArgb(255, 0x8a, 0x9a, 0xa8)), ([Math]::Max(1.0, 4 * $u))), $hoja)
    $g.FillPolygon((New-Object Drawing.SolidBrush $cian), [Drawing.PointF[]]@((New-Object Drawing.PointF ($x1 - $p), $y0), (New-Object Drawing.PointF $x1, ($y0 + $p)), (New-Object Drawing.PointF ($x1 - $p), ($y0 + $p))))

    if ($n -ge 64) {
        $lado = 116 * $u
        $g.DrawImage($blanco, (New-Object Drawing.RectangleF (($n - $lado) / 2), (52 * $u), $lado, $lado), $circulo, [Drawing.GraphicsUnit]::Pixel)
        $tramos = @(@(0.0, 0.55), @(0.35, 1.0), @(0.1, 0.8))
        for ($i = 0; $i -lt 3; $i++) {
            $y = (180 + 20 * $i) * $u; $an = 152 * $u; $xx = 52 * $u
            $c = [Drawing.Color]::FromArgb(255, ($pistas[$i] -shr 16) -band 255, ($pistas[$i] -shr 8) -band 255, $pistas[$i] -band 255)
            $g.FillRectangle((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(60, 255, 255, 255))), $xx, $y, $an, (13 * $u))
            $g.FillRectangle((New-Object Drawing.SolidBrush $c), ($xx + $an * $tramos[$i][0]), $y, ($an * ($tramos[$i][1] - $tramos[$i][0])), (13 * $u))
        }
    }
    else {
        $lado = 150 * $u
        $g.DrawImage($blanco, (New-Object Drawing.RectangleF (($n - $lado) / 2), (82 * $u), $lado, $lado), $faders, [Drawing.GraphicsUnit]::Pixel)
    }
    $g.Dispose(); return $b
}

if ($Muestra) {
    $b = New-Object Drawing.Bitmap 560, 280; $g = [Drawing.Graphics]::FromImage($b); $g.Clear([Drawing.Color]::White); $x = 8
    foreach ($n in 256, 128, 64, 48, 32, 16) { $g.DrawImage((Icono $n), $x, 12, $n, $n); $x += $n + 6 }
    $g.Dispose(); $b.Save($Muestra); return
}

# .ico: BMP de 32 bits hasta 128 px y PNG a 256 px
$partes = @()
foreach ($n in 16, 24, 32, 48, 64, 128, 256) {
    $b = Icono $n; $m = New-Object IO.MemoryStream
    if ($n -eq 256) { $b.Save($m, [Drawing.Imaging.ImageFormat]::Png) }
    else {
        $w = New-Object IO.BinaryWriter $m
        $mascara = [int]([Math]::Ceiling($n / 32) * 4) * $n
        $w.Write([int]40); $w.Write([int]$n); $w.Write([int](2 * $n)); $w.Write([int16]1); $w.Write([int16]32)
        $w.Write([int]0); $w.Write([int]($n * $n * 4 + $mascara)); $w.Write([int]0); $w.Write([int]0); $w.Write([int]0); $w.Write([int]0)
        for ($y = $n - 1; $y -ge 0; $y--) { for ($x = 0; $x -lt $n; $x++) { $w.Write([int]$b.GetPixel($x, $y).ToArgb()) } }
        $w.Write((New-Object byte[] $mascara)); $w.Flush()
    }
    $partes += , @($n, $m.ToArray())
}
$f = New-Object IO.BinaryWriter ([IO.File]::Create("$d\sesion.ico"))
$f.Write([int16]0); $f.Write([int16]1); $f.Write([int16]$partes.Count)
$pos = 6 + 16 * $partes.Count
foreach ($p in $partes) {
    $t = [byte]($p[0] % 256)
    $f.Write($t); $f.Write($t); $f.Write([byte]0); $f.Write([byte]0); $f.Write([int16]1); $f.Write([int16]32)
    $f.Write([int]$p[1].Length); $f.Write([int]$pos); $pos += $p[1].Length
}
foreach ($p in $partes) { $f.Write([byte[]]$p[1]) }
$f.Close()
