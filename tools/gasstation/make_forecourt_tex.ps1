# Draws the service station's printed things - pump faces, instructions, labels, vending fronts, newspapers, signs -
# into one sheet (texture slot kTexForecourt, material f_print). Everything on it is invented.
#   powershell -ExecutionPolicy Bypass -File tools/gasstation/make_forecourt_tex.ps1
# Cells: tools/gasstation/forecourt_cells.txt. Out: levels/city/places/service_station/tex/forecourt.png
Add-Type -AssemblyName System.Drawing
$root = Split-Path (Split-Path $PSScriptRoot)
$C = @{}
foreach ($l in Get-Content "$PSScriptRoot/forecourt_cells.txt") { if ($l -match '^(\w+) (\d+) (\d+) (\d+) (\d+)$') { $C[$matches[1]] = @([int]$matches[2], [int]$matches[3], [int]$matches[4], [int]$matches[5]) } }
$bmp = New-Object System.Drawing.Bitmap 4096, 4096, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.Clear([System.Drawing.Color]::FromArgb(255, 200, 200, 196))
$rnd = New-Object System.Random 7
$pal = @{ red = '#B3121A'; dred = '#7D0C12'; white = '#EDEBE4'; cream = '#E8DEC2'; black = '#17181A'; grey = '#8E9196'; dgrey = '#3A3D42'; navy = '#0E2244'; blue = '#1450A0'; sky = '#5FA8D8'; ice = '#D8EEF8'
          green = '#0F7A3A'; lime = '#9CC53B'; yellow = '#F2B90F'; orange = '#E8701A'; lcd = '#B9C9A4'; lcdk = '#1C241A'; wood = '#8A5A30' }
function Col($n, $a = 255) { $h = if ($pal.ContainsKey($n)) { $pal[$n] } else { $n }; $c = [System.Drawing.ColorTranslator]::FromHtml($h); [System.Drawing.Color]::FromArgb($a, $c.R, $c.G, $c.B) }
function Br($n, $a = 255) { New-Object System.Drawing.SolidBrush (Col $n $a) }
function Pn($n, $w, $a = 255) { New-Object System.Drawing.Pen (Col $n $a), ([single]$w) }
$script:ox = 0; $script:oy = 0; $script:cw = 0; $script:ch = 0
function Cell($n, $bg) { $r = $C[$n]; if (-not $r) { throw "no cell $n" }; $g.ResetClip(); $g.SetClip((New-Object System.Drawing.Rectangle $r[0], $r[1], $r[2], $r[3])); $script:ox = $r[0]; $script:oy = $r[1]; $script:cw = $r[2]; $script:ch = $r[3]; Box $bg 0 0 $r[2] $r[3] }
function Box($c, $x, $y, $w, $h, $a = 255) { $g.FillRectangle((Br $c $a), [single]($script:ox + $x), [single]($script:oy + $y), [single]$w, [single]$h) }
function Line($c, $x0, $y0, $x1, $y1, $w, $a = 255) { $g.DrawLine((Pn $c $w $a), [single]($script:ox + $x0), [single]($script:oy + $y0), [single]($script:ox + $x1), [single]($script:oy + $y1)) }
function Frame($c, $x, $y, $w, $h, $t) { $g.DrawRectangle((Pn $c $t), [single]($script:ox + $x), [single]($script:oy + $y), [single]$w, [single]$h) }
function Disc($c, $cx, $cy, $r, $a = 255) { $g.FillEllipse((Br $c $a), [single]($script:ox + $cx - $r), [single]($script:oy + $cy - $r), [single](2 * $r), [single](2 * $r)) }
function Ring($c, $cx, $cy, $r, $t) { $g.DrawEllipse((Pn $c $t), [single]($script:ox + $cx - $r), [single]($script:oy + $cy - $r), [single](2 * $r), [single](2 * $r)) }
function Poly($c, $pts, $a = 255) { $p = @(); for ($i = 0; $i -lt $pts.Count; $i += 2) { $p += New-Object System.Drawing.PointF ([single]($script:ox + $pts[$i])), ([single]($script:oy + $pts[$i + 1])) }; $g.FillPolygon((Br $c $a), [System.Drawing.PointF[]]$p) }
function RBox($c, $x, $y, $w, $h, $r) { $p = New-Object System.Drawing.Drawing2D.GraphicsPath; $X = $script:ox + $x; $Y = $script:oy + $y; $d = 2 * $r
    $p.AddArc($X, $Y, $d, $d, 180, 90); $p.AddArc($X + $w - $d, $Y, $d, $d, 270, 90); $p.AddArc($X + $w - $d, $Y + $h - $d, $d, $d, 0, 90); $p.AddArc($X, $Y + $h - $d, $d, $d, 90, 90); $p.CloseFigure(); $g.FillPath((Br $c), $p) }
function Grad($c0, $c1, $x, $y, $w, $h, $ang = 90) { $r = New-Object System.Drawing.RectangleF ([single]($script:ox + $x)), ([single]($script:oy + $y)), ([single]$w), ([single]$h); $b = New-Object System.Drawing.Drawing2D.LinearGradientBrush $r, (Col $c0), (Col $c1), ([single]$ang); $b.WrapMode = 'TileFlipXY'; $g.FillRectangle($b, $r) }
# words: centred on cx, their middle at cy, no wider than maxw
function Txt($s, $c, $cx, $cy, $px, $maxw = 0, $font = 'Arial', $style = 'Bold', $al = 'Center') {
    $f = New-Object System.Drawing.Font $font, ([single]$px), ([System.Drawing.FontStyle]$style), ([System.Drawing.GraphicsUnit]::Pixel)
    $sz = $g.MeasureString($s, $f, 9999, [System.Drawing.StringFormat]::GenericTypographic)
    if ($maxw -gt 0 -and $sz.Width -gt $maxw) { $f = New-Object System.Drawing.Font $font, ([single]($px * $maxw / $sz.Width)), ([System.Drawing.FontStyle]$style), ([System.Drawing.GraphicsUnit]::Pixel); $sz = $g.MeasureString($s, $f, 9999, [System.Drawing.StringFormat]::GenericTypographic) }
    $x = $script:ox + $cx; if ($al -eq 'Center') { $x -= $sz.Width / 2 } elseif ($al -eq 'Far') { $x -= $sz.Width }
    $g.DrawString($s, $f, (Br $c), [single]$x, [single]($script:oy + $cy - $sz.Height / 2), [System.Drawing.StringFormat]::GenericTypographic)
}
function Para($x, $y, $w, $n, $lh, $c = 'dgrey', $a = 150) { for ($i = 0; $i -lt $n; $i++) { $xx = $x; $end = $x + $w * $(if ($i -eq $n - 1) { 0.6 } else { 1.0 }); while ($xx -lt $end - 6) { $l = 6 + $rnd.Next(22); if ($xx + $l -gt $end) { $l = $end - $xx }; Box $c $xx ($y + $i * $lh) $l ($lh * 0.42) $a; $xx += $l + 5 } } }
function Bars($x, $y, $w, $h) { Box 'white' ($x - 4) ($y - 4) ($w + 8) ($h + 8); $xx = $x; while ($xx -lt $x + $w - 5) { $b = 1 + $rnd.Next(4); Box 'black' $xx $y $b $h; $xx += $b + 1 + $rnd.Next(4) } }
function Brand($cx, $cy, $s, $c = 'white') { Txt 'VIBE' $c $cx ($cy - 0.02 * $s) $s 0 'Arial Black' 'Italic'; Txt 'F U E L' $c $cx ($cy + 0.62 * $s) (0.30 * $s) }
function NoSmoke($cx, $cy, $r) { Disc 'white' $cx $cy $r; Box 'black' ($cx - 0.6 * $r) ($cy - 0.02 * $r) (0.85 * $r) (0.2 * $r); Box 'orange' ($cx + 0.28 * $r) ($cy - 0.02 * $r) (0.2 * $r) (0.2 * $r); Line 'grey' ($cx + 0.42 * $r) ($cy - 0.1 * $r) ($cx + 0.3 * $r) ($cy - 0.5 * $r) (0.08 * $r); Ring 'red' $cx $cy (0.88 * $r) (0.18 * $r); Line 'red' ($cx - 0.62 * $r) ($cy - 0.62 * $r) ($cx + 0.62 * $r) ($cy + 0.62 * $r) (0.18 * $r) }
function Digits($s, $x, $cy, $px, $w) { Box 'lcd' $x ($cy - 0.62 * $px) $w (1.24 * $px); Frame 'black' $x ($cy - 0.62 * $px) $w (1.24 * $px) 5; Txt ($s -replace '\d', '8') '#A4B490' ($x + $w - 14) $cy $px 0 'Consolas' 'Bold' 'Far'; Txt $s 'lcdk' ($x + $w - 14) $cy $px 0 'Consolas' 'Bold' 'Far' }

# ---------------------------------------------------------------- the pumps
Cell 'pump_head' 'dgrey'; Grad '#2B2E33' '#1C1E22' 0 0 1024 512
RBox 'black' 24 24 620 300 18
Txt 'THIS SALE' 'white' 62 48 24 0 'Arial' 'Bold' 'Near'; Txt '$' 'white' 82 122 60; Digits '43.18' 130 122 92 480
Txt 'LITRES' 'white' 62 196 22 0 'Arial' 'Bold' 'Near'; Digits '27.156' 160 262 74 450
RBox 'black' 24 346 620 142 18
$k = 0; foreach ($p in @(@('REGULAR', '1.59'), @('PREMIUM', '1.79'), @('DIESEL', '1.49'))) { $x = 40 + 202 * $k; Txt $p[0] 'white' ($x + 92) 370 24; Digits $p[1] $x 432 58 184; $k++ }
Brand 830 80 96; Line 'red' 676 164 1000 164 8
Txt 'PAY HERE OR INSIDE' 'white' 838 196 28 310; Txt 'Prices per litre, tax included' 'grey' 838 226 20 310 'Arial' 'Regular'
RBox 'white' 690 254 296 214 12; Txt 'HOLD NOZZLE IN' 'black' 838 284 26 270; Txt 'WHILE FILLING' 'black' 838 314 26 270; Para 712 344 252 5 18; Bars 730 440 210 18
Cell 'pump_door' 'white'; Grad '#F1EFE8' '#DCD9D0' 0 0 512 512
Poly 'red' @(0, 330, 512, 150, 512, 300, 0, 480); Poly 'dred' @(0, 480, 512, 300, 512, 322, 0, 502); Poly 'yellow' @(0, 300, 512, 120, 512, 138, 0, 318)
Brand 256 74 100 'red'; Txt 'CLEANER ENGINES.' 'dgrey' 372 444 20 250; Txt 'LONGER ROADS.' 'dgrey' 372 468 20 250
Txt 'SERVICE DOOR - AUTHORISED STAFF ONLY' 'grey' 372 496 11 250
Cell 'pump_steps' 'white'; Box 'blue' 0 0 256 62; Txt 'HOW TO FILL UP' 'white' 128 32 28 236
$st = @('Switch off engine', 'Pay by card or inside', 'Lift nozzle, pick grade', 'Fill, then hang up')
for ($i = 0; $i -lt 4; $i++) { $y = 118 + 100 * $i; Disc 'blue' 40 $y 26; Txt "$($i + 1)" 'white' 40 $y 34; Txt $st[$i] 'black' 78 ($y - 12) 18 168 'Arial' 'Bold' 'Near'; Para 78 ($y + 6) 160 2 14; if ($i) { Line 'grey' 14 ($y - 52) 242 ($y - 52) 2 } }
Box 'blue' 0 486 256 26; Txt 'NEED HELP? PRESS THE BUTTON' 'white' 128 499 14
Cell 'pump_warn' 'yellow'; Box 'black' 0 0 256 58; Txt 'WARNING' 'yellow' 128 30 38 232; NoSmoke 70 128 52; Disc 'white' 186 128 52; RBox 'black' 168 92 36 72 6; Box 'grey' 173 100 26 42; Ring 'red' 186 128 46 9; Line 'red' 154 96 218 160 9
Txt 'NO SMOKING' 'black' 70 194 17; Txt 'NO PHONES' 'black' 186 194 17; Line 'black' 14 214 242 214 3
Txt 'STOP ENGINE' 'black' 128 240 28 226; Para 18 262 220 6 16 'black' 210
Poly 'black' @(128, 372, 208, 492, 48, 492); Poly 'yellow' @(128, 392, 190, 482, 66, 482); Txt '!' 'black' 128 446 66
for ($i = 1; $i -le 4; $i++) { Cell "crown$i" 'red'; Grad '#C4161F' '#8E0D14' 0 0 256 256; Disc 'white' 128 128 104; Ring 'dred' 128 128 92 6; Txt "$i" 'black' 128 130 168 0 'Arial Black' }
$gr = @(@('grade1', 'green', '87', 'REGULAR'), @('grade2', 'red', '93', 'PREMIUM'), @('grade3', 'yellow', 'D', 'DIESEL'))
foreach ($q in $gr) { Cell $q[0] 'black'; $tc = if ($q[1] -eq 'yellow') { 'black' } else { 'white' }; RBox $q[1] 6 6 244 116 14; Txt $q[2] $tc 68 62 70 96 'Arial Black'; Txt $q[3] $tc 184 48 24 112; Txt 'PUSH' $tc 184 82 20 }
Cell 'select' 'black'; Txt 'SELECT' 'white' 128 42 40; Txt 'GRADE' 'white' 128 86 40
Cell 'card' 'dgrey'; Grad '#4B4F55' '#2E3136' 0 0 256 384; RBox 'black' 20 18 216 132 10; Grad '#1D4C8C' '#0E2A54' 30 28 196 112; Txt 'INSERT CARD' 'white' 128 66 26 180; Txt 'or tap here' 'ice' 128 100 22
Box 'black' 36 178 184 20; Poly 'lime' @(16, 188, 32, 178, 32, 198); Txt 'CARD' 'white' 128 216 20
RBox '#1A1B1E' 52 236 152 76 12; foreach ($r in 12, 24, 36) { $g.DrawArc((Pn 'white' 5), [single]($ox + 128 - $r - 10), [single]($oy + 274 - $r), [single](2 * $r), [single](2 * $r), [single]-50, [single]100) }
Box 'black' 50 336 156 12; Txt 'RECEIPT' 'white' 128 364 18
Cell 'stop' 'yellow'; Txt 'EMERGENCY' 'black' 128 26 32 240; Txt 'STOP' 'red' 128 62 46 0 'Arial Black'; Disc 'dgrey' 128 162 74; Disc 'red' 128 162 60; Disc '#D8323A' 118 150 34; Txt 'BREAK GLASS - PUSH' 'black' 128 246 15
Cell 'ext' 'red'; Txt 'FIRE' 'white' 128 34 50; Txt 'EXTINGUISHER' 'white' 128 74 28 230; RBox 'white' 14 98 228 146 8; for ($i = 0; $i -lt 3; $i++) { Box 'dred' (26 + 70 * $i) 110 62 58; Disc 'white' (57 + 70 * $i) 138 20; Txt "$($i + 1)" 'dred' (57 + 70 * $i) 139 28 }; Para 28 180 200 4 15
Cell 'nosmoke' 'white'; NoSmoke 128 104 90; Txt 'NO SMOKING' 'red' 128 226 32 232
Cell 'keypad' '#26282C'; $keys = '1', '2', '3', '4', '5', '6', '7', '8', '9', 'C', '0', 'OK'; for ($i = 0; $i -lt 12; $i++) { $x = 14 + 78 * ($i % 3); $y = 10 + 60 * [math]::Floor($i / 3); $kc = if ($i -eq 9) { 'red' } elseif ($i -eq 11) { 'green' } else { '#B9BCC0' }; RBox $kc $x $y 70 52 8; Txt $keys[$i] $(if ($kc -eq '#B9BCC0') { 'black' } else { 'white' }) ($x + 35) ($y + 26) 32 }
$ol = @(@('oil1', 'navy', '5W-30', 'ROADKEEP', 'yellow'), @('oil2', '#C9A227', '10W-40', 'ROADKEEP', 'black'), @('oil3', 'red', '20W-50', 'IRONHILL', 'white'), @('oil4', 'dgrey', '2-STROKE', 'IRONHILL', 'lime'))
foreach ($q in $ol) { Cell $q[0] $q[1]; Box 'white' 0 56 128 72; Poly $q[4] @(0, 128, 128, 104, 128, 140, 0, 164); Txt $q[3] $q[4] 64 28 26 116; Txt $q[2] 'black' 64 84 40 112 'Arial Black'; Txt 'MOTOR OIL' $(if ($q[1] -eq '#C9A227') { 'black' } else { 'white' }) 64 176 15 }
Cell 'seal' 'white'; Disc 'green' 64 64 58; Disc 'white' 64 64 44; Txt 'TESTED' 'green' 64 44 18; Txt '2026' 'black' 64 68 26; Txt 'OK' 'green' 64 92 18
Cell 'gauge' 'black'; Disc 'white' 64 64 60; for ($i = 0; $i -le 10; $i++) { $a = (225 - 27 * $i) * [math]::PI / 180; Line 'black' (64 + 44 * [math]::Cos($a)) (64 - 44 * [math]::Sin($a)) (64 + 54 * [math]::Cos($a)) (64 - 54 * [math]::Sin($a)) $(if ($i % 5) { 2 } else { 5 }) }; Line 'red' 64 64 34 34 5; Disc 'black' 64 64 7; Txt 'bar' 'black' 64 96 18
$rc = @(@('rec1', 'blue', 'PLASTIC'), @('rec2', 'green', 'PAPER'), @('rec3', 'dgrey', 'WASTE')); foreach ($q in $rc) { Cell $q[0] $q[1]; for ($i = 0; $i -lt 3; $i++) { $a = $i * 2.0944 - 1.5708; $cx = 64 + 22 * [math]::Cos($a); $cy = 50 + 22 * [math]::Sin($a); $b = $a + 1.9; Poly 'white' @(($cx + 17 * [math]::Cos($b)), ($cy + 17 * [math]::Sin($b)), ($cx + 13 * [math]::Cos($b + 2.3)), ($cy + 13 * [math]::Sin($b + 2.3)), ($cx + 13 * [math]::Cos($b - 2.3)), ($cy + 13 * [math]::Sin($b - 2.3))) }; Txt $q[2] 'white' 64 108 22 }
Cell 'washer' 'sky'; Box 'blue' 0 0 128 36; Txt 'CLEARWAY' 'white' 64 18 20 116; Txt '-20 C' 'navy' 64 64 36 0 'Arial Black'; Txt 'SCREEN WASH' 'navy' 64 102 15 116
Cell 'hazard' 'yellow'; for ($i = -1; $i -lt 10; $i++) { Poly 'black' @((60 * $i), 64, (60 * $i + 30), 64, (60 * $i + 80), 0, (60 * $i + 50), 0) }
Cell 'gasbottle' 'white'; Box 'orange' 0 0 256 40; Txt 'HEARTH GAS' 'white' 128 20 28; Txt '13 KG' 'black' 78 82 42; Poly 'red' @(204, 48, 240, 84, 204, 120, 168, 84); Poly 'white' @(204, 60, 216, 84, 204, 104, 192, 84)
Cell 'atm' 'navy'; Txt 'CASH' 'white' 88 64 66 156 'Arial Black'; Txt '24h' 'yellow' 214 64 34

# ---------------------------------------------------------------- the signs
Cell 'pylon' 'red'; Grad '#C4161F' '#970F17' 0 0 1024 400; Brand 512 156 250; Box 'black' 0 400 1024 460
$k = 0; foreach ($p in @(@('REGULAR', '1.59', 'green'), @('PREMIUM', '1.79', 'red'), @('DIESEL', '1.49', 'yellow'))) { $y = 474 + 150 * $k; Box $p[2] 24 ($y - 58) 18 116; Txt $p[0] 'white' 70 $y 66 440 'Arial' 'Bold' 'Near'; $lc = if ($k -eq 2) { '#FFC928' } else { '#58F07A' }; Txt $p[1] $lc 1000 $y 138 0 'Consolas' 'Bold' 'Far'; if ($k) { Box 'dgrey' 24 ($y - 77) 976 4 }; $k++ }
Box 'blue' 0 860 1024 164; Txt 'DINER    SHOP    AIR' 'white' 512 942 92 960
Cell 'fascia' 'red'; Grad '#C4161F' '#A31018' 0 0 1024 256; Box 'white' 0 190 1024 34; Box 'yellow' 0 228 1024 10; for ($i = 0; $i -lt 60; $i++) { $x = $rnd.Next(1024); Box '#5A2020' $x 0 (1 + $rnd.Next(5)) (20 + $rnd.Next(150)) (8 + $rnd.Next(20)) }
Cell 'menu' '#1E2420'; Frame 'wood' 6 6 500 756 14; Txt 'COAST ROAD' 'cream' 256 60 54 440 'Georgia'; Txt 'DINER' 'yellow' 256 118 64 0 'Georgia'
$mn = @(@('Two-egg breakfast', '5.50'), @('Blueberry stack', '6.25'), @('Trucker''s omelette', '7.95'), @('House burger', '8.50'), @('Fried chicken', '9.75'), @('Clam chowder', '6.95'), @('Grilled cheese', '5.25'), @('Apple pie', '3.95'), @('Milkshake', '4.25'), @('Bottomless coffee', '1.95'))
for ($i = 0; $i -lt 10; $i++) { $y = 190 + 52 * $i; Txt $mn[$i][0] 'cream' 40 $y 28 0 'Georgia' 'Regular' 'Near'; Txt $mn[$i][1] 'yellow' 472 $y 28 0 'Georgia' 'Bold' 'Far'; Line 'grey' 40 ($y + 22) 472 ($y + 22) 1 120 }
Txt 'Breakfast all day' 'orange' 256 724 28 0 'Georgia' 'Italic'
Cell 'bench' '#3B2A1B'; Txt 'REST A WHILE. THE ROAD WILL WAIT.' 'cream' 256 64 30 470 'Georgia'
Cell 'map' 'cream'; Box 'navy' 0 0 512 74; Txt 'COAST ROAD AND BEYOND' 'white' 256 38 34 480; Poly '#8FC3DC' @(512, 74, 512, 640, 330, 640, 380, 520, 340, 400, 400, 280, 360, 160, 400, 74); Poly '#B9CF95' @(0, 74, 180, 74, 230, 220, 150, 380, 0, 420)
foreach ($pn in 'white', 'red') { $w = if ($pn -eq 'white') { 16 } else { 8 }; $pts = @(330, 74, 300, 180, 330, 300, 270, 420, 300, 540, 260, 640); for ($i = 0; $i -lt 10; $i += 2) { Line $pn $pts[$i] $pts[$i + 1] $pts[$i + 2] $pts[$i + 3] $w }; Line $pn 0 330 330 300 $w }; Line 'sky' 0 480 270 420 6; Line 'sky' 270 420 350 440 6
Disc 'yellow' 312 230 16; Txt 'YOU ARE HERE' 'black' 216 230 20; foreach ($q in @(@('Castle', 90, 300), @('Airfield', 160, 130), @('Launch pad', 210, 500), @('Beach', 410, 470), @('Quarry', 60, 560))) { Disc 'dgrey' $q[1] $q[2] 7; Txt $q[0] 'black' ($q[1] + 14) $q[2] 20 0 'Arial' 'Bold' 'Near' }; Frame 'dgrey' 3 3 506 634 6

# ---------------------------------------------------------------- the machines
Cell 'ice' 'blue'; Grad '#0F3C86' '#4FA5DC' 0 0 1024 1024
Poly '#7FC0E6' @(0, 800, 180, 480, 300, 620, 470, 330, 640, 600, 770, 450, 1024, 780, 1024, 1024, 0, 1024); Poly 'white' @(470, 330, 400, 455, 440, 440, 470, 480, 510, 430, 556, 470); Poly 'white' @(180, 480, 130, 570, 180, 552, 214, 580, 240, 552); Poly 'white' @(770, 450, 700, 534, 760, 520, 800, 550, 850, 536)
Txt 'ICE' 'white' 512 180 330 0 'Arial Black' 'Italic'; for ($i = 0; $i -lt 46; $i++) { $x = $rnd.Next(1024); $y = 700 + $rnd.Next(300); $s = 26 + $rnd.Next(56); $t = $s * 0.35; Poly 'ice' @($x, $y, ($x + $s), ($y - $t), ($x + $s + $t), ($y + $s * 0.6), ($x + $t), ($y + $s)) 225; Poly 'white' @($x, $y, ($x + $s), ($y - $t), ($x + $s * 0.9), ($y + $t * 0.3), ($x + $t * 0.6), ($y + $t)) 240 }
RBox 'white' 330 372 364 76 20; Txt '2 KG  -  2.50' 'navy' 512 412 48 340; RBox 'navy' 270 946 484 62 14; Txt 'PAY INSIDE FIRST' 'white' 512 978 40
Cell 'vend_a' 'red'; Grad '#D01A24' '#7A0A10' 0 0 512 1024 60; for ($i = 0; $i -lt 26; $i++) { Disc 'white' $rnd.Next(512) (60 + $rnd.Next(900)) (4 + $rnd.Next(22)) 46 }; Poly 'white' @(0, 560, 512, 380, 512, 440, 0, 620); Txt 'FIZZ' 'white' 246 190 190 410 'Arial Black' 'Italic'; Txt 'COLA' 'yellow' 256 320 90 0 'Arial Black' 'Italic'
RBox '#9A0D14' 176 560 160 390 26; RBox 'grey' 190 540 132 30 10; RBox 'grey' 190 942 132 26 8; Poly 'white' @(176, 800, 336, 700, 336, 760, 176, 860); Txt 'FIZZ' 'white' 256 670 58 0 'Arial Black' 'Italic'; for ($i = 0; $i -lt 40; $i++) { Disc 'ice' (178 + $rnd.Next(156)) (580 + $rnd.Next(350)) (2 + $rnd.Next(5)) 200 }
Cell 'vend_b' 'navy'; Grad '#F29A1D' '#C23A14' 0 0 512 1024; Txt 'SNACK' 'white' 256 150 130 470 'Arial Black'; Txt 'STOP' 'white' 256 280 150 470 'Arial Black'; for ($i = 0; $i -lt 34; $i++) { $x = $rnd.Next(512); $y = 420 + $rnd.Next(560); $r = 26 + $rnd.Next(40); Disc '#F6C65B' $x $y $r; Disc '#E9A93A' ($x + $r * 0.2) ($y + $r * 0.2) ($r * 0.62); Disc '#F9D98A' ($x - $r * 0.3) ($y - $r * 0.3) ($r * 0.22) }
Cell 'air' 'blue'; Txt 'AIR' 'white' 128 60 92 0 'Arial Black'; Txt 'TYRE PRESSURE' 'white' 128 116 22; RBox 'white' 16 140 224 170 8; $k = 0; foreach ($p in @(@('Small car', '2.2'), @('Saloon', '2.4'), @('Van / 4x4', '2.8'), @('Trailer', '3.5'))) { $y = 164 + 40 * $k; Txt $p[0] 'black' 28 $y 21 0 'Arial' 'Bold' 'Near'; Txt $p[1] 'red' 228 $y 25 0 'Arial' 'Bold' 'Far'; Line 'grey' 24 ($y + 20) 232 ($y + 20) 1; $k++ }; Txt 'Set on cold tyres' 'white' 128 334 19; Para 24 360 208 5 18 'white' 200; Txt '1.00' 'yellow' 128 478 48
Cell 'vac' 'yellow'; Txt 'VACUUM' 'black' 128 52 50 232 'Arial Black'; Txt '4 MINUTES' 'black' 128 100 28; Disc 'black' 128 200 70; Txt '1.00' 'yellow' 128 200 56; for ($i = 0; $i -lt 3; $i++) { $y = 316 + 46 * $i; Disc 'black' 34 $y 16; Txt "$($i + 1)" 'yellow' 34 $y 22; Para 60 ($y - 10) 176 2 15 'black' 220 }; Txt 'NO LIQUIDS - NO HOT ASH' 'red' 128 484 17 236
Cell 'ev' '#101418'; Grad '#16202A' '#0A0E12' 0 0 256 512; RBox '#123B2A' 14 20 228 270 12; Txt 'READY' '#66F2A0' 128 60 42; Poly '#66F2A0' @(140, 90, 90, 180, 124, 180, 108, 246, 168, 150, 132, 150); Txt '150 kW' 'white' 128 270 28; Txt 'TAP CARD TO START' 'white' 128 326 20 220; RBox '#2A3138' 58 350 140 80 10; foreach ($r in 12, 24, 36) { $g.DrawArc((Pn '#66F2A0' 5), [single]($ox + 116 - $r), [single]($oy + 390 - $r), [single](2 * $r), [single](2 * $r), [single]-50, [single]100) }; Para 24 452 208 3 16 'white' 150
Cell 'phone' 'blue'; Txt 'PHONE' 'white' 128 44 58 232 'Arial Black'; RBox 'white' 16 88 224 250 8; Txt 'EMERGENCY' 'red' 128 116 28; Txt 'FREE CALL' 'black' 128 148 22; Para 30 174 196 9 17; for ($i = 0; $i -lt 4; $i++) { Box 'yellow' 16 (356 + 36 * $i) 224 30; Para 26 (366 + 36 * $i) 200 1 16 'black' 220 }
Cell 'gas_sign' 'orange'; Box 'white' 0 200 1024 56; Txt 'HEARTH GAS' 'white' 440 100 128 700 'Arial Black' 'Italic'; Poly 'yellow' @(890, 16, 950, 110, 890, 186, 830, 110); Poly 'red' @(890, 60, 922, 118, 890, 172, 858, 118); Txt 'SWAP YOUR EMPTY BOTTLE - ASK AT THE COUNTER' 'black' 512 228 36 960
$nw = @(@('news1', 'THE COAST HERALD', 'ROCKET CLEARS', 'PAD AT DAWN', 'black'), @('news2', 'MORNING PIER', 'BRIDGE WORKS', 'DONE AT LAST', 'red'), @('news3', 'ISLAND TIMES', 'STORM MISSES', 'THE HARBOUR', 'navy'))
foreach ($q in $nw) { Cell $q[0] '#E9E5D8'; Txt $q[1] $q[4] 128 26 30 236 'Georgia'; Line 'black' 10 46 246 46 2; Txt $q[2] 'black' 128 72 32 236; Txt $q[3] 'black' 128 104 32 236; Grad '#7F8C95' '#3D464D' 12 126 150 110; Poly '#C9CDD0' @(30, 236, 78, 160, 100, 200, 122, 176, 162, 236) 200; Para 172 128 74 10 12; Para 12 246 112 10 13; Para 134 246 112 10 13 }
Cell 'special' '#22282B'; Txt 'TODAY' 'yellow' 128 46 52 0 'Segoe Print'; Txt 'Meatloaf' 'white' 128 116 42 0 'Segoe Print' 'Regular'; Txt 'mash + gravy' 'white' 128 168 32 0 'Segoe Print' 'Regular'; Txt '+ pie' 'white' 128 214 34 0 'Segoe Print' 'Regular'; Txt '6.95' 'orange' 128 284 68 0 'Segoe Print'; Line 'white' 40 330 216 326 3; Txt 'come on in' '#8FD0A0' 128 356 24 0 'Segoe Print' 'Regular'
Cell 'skip' 'green'; Txt 'GENERAL WASTE' 'white' 256 62 52 480; Txt 'NO HOT ASHES' 'yellow' 256 118 36; Para 60 156 392 4 20 'white' 190
Cell 'trade' 'blue'; Txt 'CARDBOARD' 'white' 256 62 62 480; Txt 'FLATTEN BOXES PLEASE' 'yellow' 256 122 34; Para 60 160 392 4 20 'white' 190
foreach ($q in @(@('in', 'green', 'IN'), @('out', 'red', 'OUT'))) { Cell $q[0] $q[1]; Frame 'white' 10 10 492 236 8; Txt $q[2] 'white' 178 130 170 290 'Arial Black'; Poly 'white' @(370, 60, 470, 128, 370, 196, 370, 156, 330, 156, 330, 100, 370, 100) }
Cell 'wood' '#5A3A1E'; Txt 'FIREWOOD' 'cream' 256 90 86 480 'Georgia'; Txt '6.00 a bundle' 'yellow' 256 180 56 0 'Georgia' 'Italic'; Txt 'Dry oak and birch' 'cream' 256 260 40 0 'Georgia' 'Regular'; Txt 'PAY INSIDE' 'white' 256 330 40
Cell 'clear' 'yellow'; Box 'black' 0 0 512 10; Box 'black' 0 118 512 10; Txt 'CLEARANCE 4.9 m' 'black' 256 64 58 480
Cell 'hours' 'white'; Txt 'OPEN' 'green' 128 44 56 0 'Arial Black'; Txt '24' 'red' 128 126 110 0 'Arial Black'; Txt 'HOURS' 'black' 128 206 40
Cell 'cctv' 'white'; Box 'yellow' 0 0 256 60; Txt 'CAMERAS' 'black' 128 32 40 236; RBox 'black' 60 98 116 56 8; Disc 'grey' 176 126 22; Disc 'black' 180 126 13; Line 'black' 90 154 76 190 10; Txt 'YOU ARE ON FILM' 'black' 128 222 22 236

# ---------------------------------------------------------------- a year of weather over everything: faded, scuffed, dusty
$g.ResetClip()
for ($i = 0; $i -lt 2600; $i++) { $x = $rnd.Next(4096); $y = $rnd.Next(2048); $a = 6 + $rnd.Next(16); if ($i % 3) { $g.FillEllipse((Br '#6B6152' $a), $x, $y, 2 + $rnd.Next(9), 2 + $rnd.Next(5)) } else { $g.DrawLine((Pn '#F4F1E8' 1 (20 + $rnd.Next(40))), $x, $y, $x + $rnd.Next(60) - 30, $y + $rnd.Next(24) - 12) } }
. "$PSScriptRoot/shop_cells.ps1"      # (the shop's half, 2026-12-26: clean - it hangs indoors)
$g.Dispose()
$dir = "$root/levels/city/places/service_station/tex"; [void](New-Item -ItemType Directory -Force $dir)
$bmp.Save("$dir/forecourt.png", [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
"forecourt.png written: $((Get-Item "$dir/forecourt.png").Length) bytes"
