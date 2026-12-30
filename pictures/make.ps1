# Makes a loading screen picture for a bonus level from a screenshot (at least 1100 pixels wide, no menus or text in it).
#   pictures\make.ps1 <screenshot> <cave|cloud|ice|lava> [how far down the strip starts, 0 to 1]
# The page shows a strip of 1100 x 330 with round corners; the picture is made at 1.5 times that. Then run installer\build.cmd.
param([string]$Shot, [ValidateSet('cave', 'cloud', 'ice', 'lava')][string]$World, [double]$Down = 0.5)
Add-Type -AssemblyName System.Drawing
$im = [Drawing.Image]::FromFile((Resolve-Path $Shot)); $W = 1650; $H = 495; $R = 90; $cw = $im.Width; $ch = $cw * $H / $W
if ($ch -gt $im.Height) { $ch = $im.Height; $cw = $ch * $W / $H }
$x = ($im.Width - $cw) / 2; $y = ($im.Height - $ch) * $Down
$flat = New-Object Drawing.Bitmap $W, $H; $g = [Drawing.Graphics]::FromImage($flat); $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'
$g.DrawImage($im, (New-Object Drawing.RectangleF 0, 0, $W, $H), (New-Object Drawing.RectangleF $x, $y, $cw, $ch), 'Pixel'); $g.Dispose()
$out = New-Object Drawing.Bitmap $W, $H; $g = [Drawing.Graphics]::FromImage($out); $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'; $p = New-Object Drawing.Drawing2D.GraphicsPath
$p.AddArc(0, 0, $R, $R, 180, 90); $p.AddArc($W - $R, 0, $R, $R, 270, 90); $p.AddArc($W - $R, $H - $R, $R, $R, 0, 90); $p.AddArc(0, $H - $R, $R, $R, 90, 90); $p.CloseFigure()
$g.FillPath((New-Object Drawing.TextureBrush $flat), $p); $g.Dispose(); $out.Save((Join-Path $PSScriptRoot "physx_load_$World.png"), [Drawing.Imaging.ImageFormat]::Png); $im.Dispose()
