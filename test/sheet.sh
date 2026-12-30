#!/bin/bash
# test/sheet.sh <out.png> <columns> <picture>... : pictures side by side
o=$1; c=$2; shift 2; powershell.exe -NoProfile -Command "Add-Type -AssemblyName System.Drawing; \$f='$*'.Split(' '); \$c=$c; \$r=[Math]::Ceiling(\$f.Count/\$c); \$W=960;\$H=540; \$s=New-Object Drawing.Bitmap (\$c*\$W),(\$r*\$H); \$g=[Drawing.Graphics]::FromImage(\$s); \$g.InterpolationMode='HighQualityBicubic'; \$i=0; foreach(\$n in \$f){ \$m=[Drawing.Image]::FromFile(\$n); \$g.DrawImage(\$m,(\$i%\$c)*\$W,[Math]::Floor(\$i/\$c)*\$H,\$W,\$H); \$m.Dispose(); \$i++ }; \$s.Save('$o')"
