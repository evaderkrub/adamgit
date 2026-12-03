# Regenerates assets/icons/app.ico: a dark rounded tile holding a 2x2 grid of
# panels, one in the accent color -- a docked workspace in miniature.
# Kept as a script so a fork can recolor its icon instead of shipping this one.
Add-Type -AssemblyName System.Drawing
$out = Join-Path $PSScriptRoot '..\assets\icons\app.ico'
$sizes = 256, 64, 48, 32, 16
$images = @()
function Rounded($x, $y, $w, $h, $r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = [Math]::Max(0.5, $r * 2)
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); return $p
}
foreach ($size in $sizes) {
    $bitmap = New-Object System.Drawing.Bitmap $size, $size
    $g = [System.Drawing.Graphics]::FromImage($bitmap)
    $g.SmoothingMode = 'AntiAlias'
    $g.Clear([System.Drawing.Color]::Transparent)
    $u = $size / 64.0
    $g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 25, 26, 31))), (Rounded (2 * $u) (2 * $u) (60 * $u) (60 * $u) (13 * $u)))
    $accent = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 200, 48, 48))
    $panel = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(255, 72, 76, 88))
    $g.FillPath($accent, (Rounded (13 * $u) (13 * $u) (17 * $u) (22 * $u) (3.5 * $u)))
    $g.FillPath($panel, (Rounded (34 * $u) (13 * $u) (17 * $u) (13 * $u) (3.5 * $u)))
    $g.FillPath($panel, (Rounded (34 * $u) (30 * $u) (17 * $u) (21 * $u) (3.5 * $u)))
    $g.FillPath($panel, (Rounded (13 * $u) (39 * $u) (17 * $u) (12 * $u) (3.5 * $u)))
    $g.Dispose()
    $stream = New-Object System.IO.MemoryStream
    $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $images += , $stream.ToArray()
    $bitmap.Dispose()
}
# ICO container with PNG-compressed entries (supported since Windows Vista).
$file = New-Object System.IO.MemoryStream
$w = New-Object System.IO.BinaryWriter $file
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $dim = if ($sizes[$i] -ge 256) { 0 } else { $sizes[$i] }
    $w.Write([Byte]$dim); $w.Write([Byte]$dim); $w.Write([Byte]0); $w.Write([Byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32)
    $w.Write([UInt32]$images[$i].Length); $w.Write([UInt32]$offset)
    $offset += $images[$i].Length
}
foreach ($image in $images) { $w.Write($image) }
[System.IO.File]::WriteAllBytes($out, $file.ToArray())
"Wrote $out"
