# Draws pc/res/icrcpy.ico: a phone with a mouse pointer. Run again after changing the drawing.
param([string]$Out = (Join-Path (Split-Path $PSScriptRoot) 'pc\res\icrcpy.ico'), [string]$Preview = '')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function New-RoundRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
  $p = New-Object Drawing.Drawing2D.GraphicsPath
  $d = 2 * $r
  $p.AddArc($x, $y, $d, $d, 180, 90)
  $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
  $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
  $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
  $p.CloseFigure()
  $p
}

# Everything is laid out on a 256 x 256 square. Small icons get bolder shapes and no details.
function New-Picture([int]$size) {
  $small = $size -le 32
  $big = New-Object Drawing.Bitmap 1024, 1024
  $g = [Drawing.Graphics]::FromImage($big)
  $g.SmoothingMode = 'AntiAlias'
  $g.ScaleTransform(4, 4)
  $white = [Drawing.Brushes]::White
  $navy = [Drawing.Color]::FromArgb(28, 34, 74)
  $from = New-Object Drawing.PointF 0, 0
  $to = New-Object Drawing.PointF 256, 256
  $light = [Drawing.Color]::FromArgb(74, 158, 255)
  $deep = [Drawing.Color]::FromArgb(72, 66, 214)
  $blue = New-Object Drawing.Drawing2D.LinearGradientBrush $from, $to, $light, $deep
  $g.FillPath($blue, (New-RoundRect 8 8 240 240 54))

  if ($small) { $phone = New-RoundRect 58 32 112 192 26; $screen = New-RoundRect 78 54 72 148 8 }
  else { $phone = New-RoundRect 64 34 108 188 24; $screen = New-RoundRect 76 46 84 164 13 }
  $g.FillPath($white, $phone)
  $g.FillPath((New-Object Drawing.SolidBrush $navy), $screen)
  if (-not $small) { $g.FillPath($white, (New-RoundRect 104 55 28 7 3.4)) }

  # The pointer, with its tip on the phone's screen.
  if ($small) { $k = 1.1; $x = 106; $y = 92; $line = 28 } else { $k = 1.0; $x = 116; $y = 108; $line = 18 }
  $shape = @(0, 0), @(0, 104), @(25, 81), @(42, 119), @(62, 110), @(45, 73), @(78, 73)
  $points = [Drawing.PointF[]]($shape | ForEach-Object { New-Object Drawing.PointF ($x + $k * $_[0]), ($y + $k * $_[1]) })
  $edge = New-Object Drawing.Pen $navy, $line
  $edge.LineJoin = 'Round'
  $g.DrawPolygon($edge, $points)
  $g.FillPolygon($white, $points)
  $g.Dispose()

  # Halving first keeps thin lines: one large step would skip pixels.
  while ($big.Width -ge 4 * $size) {
    $half = New-Object Drawing.Bitmap ([int]($big.Width / 2)), ([int]($big.Height / 2))
    $h = [Drawing.Graphics]::FromImage($half)
    $h.InterpolationMode = 'HighQualityBilinear'
    $h.PixelOffsetMode = 'HighQuality'
    $h.DrawImage($big, 0, 0, $half.Width, $half.Height)
    $h.Dispose()
    $big = $half
  }
  $result = New-Object Drawing.Bitmap $size, $size
  $g = [Drawing.Graphics]::FromImage($result)
  $g.InterpolationMode = 'HighQualityBicubic'
  $g.PixelOffsetMode = 'HighQuality'
  $edges = New-Object Drawing.Imaging.ImageAttributes
  $edges.SetWrapMode('TileFlipXY')
  $g.DrawImage($big, (New-Object Drawing.Rectangle 0, 0, $size, $size), 0, 0, $big.Width, $big.Height, 'Pixel', $edges)
  $g.Dispose()
  $result
}

function Get-IconImage([Drawing.Bitmap]$b) {
  $m = New-Object IO.MemoryStream
  if ($b.Width -ge 256) {
    $b.Save($m, [Drawing.Imaging.ImageFormat]::Png)
    return , $m.ToArray()
  }
  $n = $b.Width
  $w = New-Object IO.BinaryWriter $m
  $w.Write([int]40); $w.Write([int]$n); $w.Write([int](2 * $n)); $w.Write([int16]1); $w.Write([int16]32)
  foreach ($i in 1..6) { $w.Write([int]0) }
  $area = New-Object Drawing.Rectangle 0, 0, $n, $n
  $data = $b.LockBits($area, 'ReadOnly', 'Format32bppArgb')
  $row = New-Object byte[] (4 * $n)
  for ($y = $n - 1; $y -ge 0; $y--) {
    [Runtime.InteropServices.Marshal]::Copy([IntPtr]($data.Scan0.ToInt64() + $y * $data.Stride), $row, 0, $row.Length)
    $w.Write($row)
  }
  $b.UnlockBits($data)
  $mask = New-Object byte[] ([int]($n * [Math]::Ceiling($n / 32) * 4))  # the old transparency mask, unused
  $w.Write($mask)
  , $m.ToArray()
}

$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$pictures = @($sizes | ForEach-Object { New-Picture $_ })
$images = @($pictures | ForEach-Object { , (Get-IconImage $_) })
$file = New-Object IO.MemoryStream
$w = New-Object IO.BinaryWriter $file
$w.Write([int16]0); $w.Write([int16]1); $w.Write([int16]$sizes.Count)
$at = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $n = [byte]($sizes[$i] % 256)  # 0 stands for 256
  $w.Write($n); $w.Write($n); $w.Write([int16]0); $w.Write([int16]1); $w.Write([int16]32)
  $w.Write([int]$images[$i].Length); $w.Write([int]$at)
  $at += $images[$i].Length
}
foreach ($image in $images) { $w.Write([byte[]]$image) }
[IO.File]::WriteAllBytes($Out, $file.ToArray())

if ($Preview) {
  $sheet = New-Object Drawing.Bitmap 900, 560
  $g = [Drawing.Graphics]::FromImage($sheet)
  $g.Clear([Drawing.Color]::FromArgb(243, 243, 243))
  $g.FillRectangle((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(32, 32, 32))), 0, 280, 900, 280)
  $g.InterpolationMode = 'NearestNeighbor'
  $g.PixelOffsetMode = 'Half'
  foreach ($top in 0, 280) {
    $x = 12
    foreach ($p in $pictures[8, 6, 5, 3, 2, 0]) { $g.DrawImage($p, $x, $top + 12, $p.Width, $p.Height); $x += $p.Width + 12 }
    $x = 290
    foreach ($p in $pictures[0, 2, 3]) { $g.DrawImage($p, $x, $top + 110, 160, 160); $x += 170 }
  }
  $sheet.Save($Preview, [Drawing.Imaging.ImageFormat]::Png)
}
