# Generates the app icon (gradient tile + lightning bolt) as a multi-size PNG-based .ico
param([Parameter(Mandatory)][string]$Out)
Add-Type -AssemblyName System.Drawing

function New-IconPng([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $s = $size / 64.0
    $g.ScaleTransform($s, $s)
    $r = New-Object System.Drawing.RectangleF 2, 2, 60, 60
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = 32
    $path.AddArc(2, 2, $d, $d, 180, 90); $path.AddArc(62 - $d, 2, $d, $d, 270, 90)
    $path.AddArc(62 - $d, 62 - $d, $d, $d, 0, 90); $path.AddArc(2, 62 - $d, $d, $d, 90, 90); $path.CloseFigure()
    $br = New-Object System.Drawing.Drawing2D.LinearGradientBrush ([System.Drawing.PointF]::new(0, 0)), ([System.Drawing.PointF]::new(64, 64)),
        ([System.Drawing.Color]::FromArgb(255, 0x7C, 0x5C, 0xFF)), ([System.Drawing.Color]::FromArgb(255, 0x22, 0xD3, 0xEE))
    $g.FillPath($br, $path)
    $bolt = [System.Drawing.PointF[]]@(
        [System.Drawing.PointF]::new(36, 9), [System.Drawing.PointF]::new(17, 36), [System.Drawing.PointF]::new(30, 36),
        [System.Drawing.PointF]::new(26, 56), [System.Drawing.PointF]::new(47, 27), [System.Drawing.PointF]::new(34, 27))
    $g.FillPolygon([System.Drawing.Brushes]::White, $bolt)
    $g.Dispose()
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    return ,$ms.ToArray()
}

$sizes = 16, 24, 32, 48, 64, 256
$pngs = foreach ($sz in $sizes) { ,(New-IconPng $sz) }
$fs = [System.IO.File]::Create($Out)
$w = New-Object System.IO.BinaryWriter $fs
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $sz = $sizes[$i]; $b = if ($sz -ge 256) { 0 } else { $sz }
    $w.Write([byte]$b); $w.Write([byte]$b); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32); $w.Write([UInt32]$pngs[$i].Length); $w.Write([UInt32]$offset)
    $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $w.Write($p) }
$w.Close()
Write-Host "Icon written: $Out"
