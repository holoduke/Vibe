# The shop's printed things (2026-12-26): the lower half of forecourt.png - menu boards, screens, pictures, covers, packets,
# price tickets. Run by make_forecourt_tex.ps1 (its Cell / Box / Txt helpers). Every name on it is invented.
$g.ResetClip(); $script:ox = 0; $script:oy = 0
$pal += @{ ink = '#15191A'; board = '#141B19'; brass = '#D9A95B'; oat = '#EFE6D3'; clay = '#B4532F'; moss = '#2F4A3A'; pine = '#173A30'; foam = '#FBF7EE'; bean = '#3B2114'; crust = '#C98A3F'; plum = '#5A2A44'; rose = '#D98A86'; sea = '#2C6B78'; sand = '#D8BE93'; berry = '#A32640'; leaf = '#6E9A4B' }
Box 'black' 0 2048 4096 2048
function Cup($x, $y, $s, $c, $lid = $true) {      # a paper cup, s tall, its middle at x, its foot at y
    Poly $c @(($x - 0.25 * $s), ($y - $s), ($x + 0.25 * $s), ($y - $s), ($x + 0.18 * $s), $y, ($x - 0.18 * $s), $y)
    Poly 'bean' @(($x - 0.232 * $s), ($y - 0.72 * $s), ($x + 0.232 * $s), ($y - 0.72 * $s), ($x + 0.205 * $s), ($y - 0.36 * $s), ($x - 0.205 * $s), ($y - 0.36 * $s)) 210
    if ($lid) { RBox 'ink' ($x - 0.28 * $s) ($y - 1.06 * $s) (0.56 * $s) (0.08 * $s) (0.02 * $s); RBox 'ink' ($x - 0.22 * $s) ($y - 1.14 * $s) (0.44 * $s) (0.10 * $s) (0.03 * $s) }
}
function Croissant($x, $y, $s) { for ($i = 0; $i -lt 7; $i++) { $t = ($i - 3) / 3.0; $r = $s * (0.30 - 0.15 * [Math]::Abs($t)); $cx = $x + $s * 0.62 * $t; $cy = $y + $s * 0.30 * $t * $t; Disc 'crust' $cx $cy $r; Disc '#E2B06A' ($cx - 0.12 * $r) ($cy - 0.25 * $r) ($r * 0.62) 150 } }
function Burger($x, $y, $s) { $gx = $script:ox + $x; $gy = $script:oy + $y; $g.FillPie((Br 'crust'), [single]($gx - $s), [single]($gy - $s), [single](2 * $s), [single](1.5 * $s), 180, 180); RBox 'leaf' ($x - 1.05 * $s) ($y - 0.27 * $s) (2.1 * $s) (0.16 * $s) (0.07 * $s); RBox 'bean' ($x - $s) ($y - 0.14 * $s) (2 * $s) (0.24 * $s) (0.1 * $s); RBox 'yellow' ($x - 0.98 * $s) ($y + 0.07 * $s) (1.96 * $s) (0.08 * $s) (0.03 * $s); RBox 'crust' ($x - 0.96 * $s) ($y + 0.15 * $s) (1.92 * $s) (0.28 * $s) (0.12 * $s) }
# ---- the menu boards over the coffee counter
$menus = @(
    @('s_menu1', 'ESPRESSO', @(@('Espresso', '1.60'), @('Double', '1.95'), @('Cortado', '2.30'), @('Flat white', '2.60'), @('Cappuccino', '2.60'), @('Latte', '2.75'), @('Mocha', '3.10')), 'cup'),
    @('s_menu2', 'FILTER + COLD', @(@('House filter', '1.90'), @('Pour over', '2.95'), @('Batch, to go', '1.75'), @('Cold brew', '2.90'), @('Iced latte', '3.10'), @('Oat or soy', '+0.35'), @('Own cup', '-0.25')), 'ice'),
    @('s_menu3', 'BAKED TODAY', @(@('Butter croissant', '1.65'), @('Cinnamon knot', '1.95'), @('Berry muffin', '1.95'), @('Sourdough slice', '1.20'), @('Seed loaf', '3.80'), @('Carrot cake', '2.60'), @('Oat cookie', '1.30')), 'croi'),
    @('s_menu4', 'HOT KITCHEN', @(@('Roast beef roll', '5.40'), @('Smoked cheese melt', '4.60'), @('Chicken pie', '4.20'), @('Soup of the day', '3.70'), @('Loaded potato', '4.10'), @('Breakfast bun', '3.90'), @('Meal + drink', '+1.50')), 'burg'))
foreach ($m in $menus) {
    Cell $m[0] 'board'; Grad '#1A2421' '#0E1312' 0 0 512 768
    Txt $m[1] 'brass' 256 58 46 450 'Bahnschrift'; Line 'brass' 40 96 472 96 3
    $y = 142; foreach ($r in $m[2]) { Txt $r[0] 'foam' 42 $y 33 320 'Bahnschrift' 'Regular' 'Near'; Txt $r[1] 'brass' 470 $y 33 0 'Bahnschrift' 'Bold' 'Far'; Line '#3B4A44' 42 ($y + 28) 470 ($y + 28) 1; $y += 58 }
    switch ($m[3]) {
        'cup' { Cup 150 730 150 'foam'; Cup 262 730 118 'clay'; Cup 356 730 92 'foam' $false }
        'ice' { foreach ($x in 150, 280, 400) { Poly '#7A4A2A' @(($x - 40), 590, ($x + 40), 590, ($x + 30), 728, ($x - 30), 728); Poly '#E8CFA6' @(($x - 40), 590, ($x + 40), 590, ($x + 35), 640, ($x - 36), 655) 220; for ($i = 0; $i -lt 4; $i++) { Box 'ice' ($x - 26 + 14 * $i) (600 + 9 * ($i % 2)) 15 15 150 }; Line 'foam' ($x + 6) 556 ($x - 4) 700 5 } }
        'croi' { Croissant 160 650 110; Disc 'crust' 370 655 70; Ring 'bean' 370 655 52 9; Ring 'bean' 370 655 32 8; Disc 'bean' 370 655 12 }
        'burg' { Burger 180 670 92; Poly 'clay' @(320, 610, 430, 610, 410, 728, 340, 728); for ($i = 0; $i -lt 8; $i++) { Box 'yellow' (322 + 13 * $i) (560 + 9 * ($i % 3)) 9 66 } }
    }
}
# ---- three framed prints: the coast, a coffee branch, the road
Cell 's_art1' 'oat'; Grad '#F0C48A' '#D9705A' 36 36 440 420; Disc 'foam' 330 250 62; Poly 'sea' @(36, 430, 476, 380, 476, 620, 36, 620); Poly '#3F8794' @(36, 500, 476, 470, 476, 540, 36, 570) 180; Poly 'moss' @(36, 330, 150, 280, 210, 390, 300, 470, 36, 640); Poly 'pine' @(36, 470, 130, 450, 260, 640, 36, 730); Box 'foam' 128 214 26 74; Poly 'clay' @(122, 214, 160, 214, 141, 188); Box 'oat' 36 620 440 112; Txt 'THE LONG COAST' 'ink' 256 664 38 420 'Bahnschrift'; Txt 'road no. 9' 'clay' 256 706 24 0 'Georgia' 'Italic'
Cell 's_art2' 'foam'; for ($i = 0; $i -lt 9; $i++) { $y = 640 - 62 * $i; $sd = if ($i % 2) { 1 } else { -1 }; $x = 250 + 14 * [Math]::Sin($i); Poly $(if ($i % 3) { 'moss' } else { 'leaf' }) @($x, $y, ($x + $sd * 90), ($y - 74), ($x + $sd * 176), ($y - 70), ($x + $sd * 110), ($y - 8)); Disc 'berry' ($x - $sd * 26) ($y - 14) 17; Disc 'clay' ($x - $sd * 52) ($y - 2) 15 }; Line 'bean' 262 700 248 80 7; Txt 'COFFEA' 'ink' 256 732 30 0 'Georgia' 'Regular'
Cell 's_art3' 'pine'; Poly 'moss' @(0, 420, 170, 250, 300, 400, 420, 290, 512, 390, 512, 768, 0, 768); Poly 'ink' @(190, 768, 330, 768, 268, 380, 254, 380); for ($i = 0; $i -lt 7; $i++) { $y = 740 - 52 * $i; $w = 9 - $i; Box 'brass' (259 - $w / 2) $y $w (30 - 3 * $i) }; Disc 'brass' 256 220 70; Txt 'KEEP' 'foam' 256 80 70 0 'Bahnschrift'; Txt 'GOING' 'foam' 256 146 70 0 'Bahnschrift'
# ---- screens
Cell 's_pos' '#0F1720'; Box '#1C2A36' 0 0 512 46; Txt 'TILL 1' 'foam' 16 24 24 0 'Bahnschrift' 'Bold' 'Near'; Txt '13:05' 'foam' 496 24 24 0 'Bahnschrift' 'Bold' 'Far'
$cl = 'clay', 'moss', 'sea', 'crust', 'plum', 'berry'; for ($r = 0; $r -lt 4; $r++) { for ($q = 0; $q -lt 4; $q++) { RBox $cl[($r * 3 + $q) % 6] (12 + 78 * $q) (58 + 80 * $r) 70 72 8; Box 'foam' (22 + 78 * $q) (112 + 80 * $r) 48 5 190 } }
RBox 'foam' 334 58 166 238 6; $k = 0; foreach ($t in 'Filter coffee  1.90', 'Croissant  1.65', 'Pump 3  43.18', 'Water 0.5  1.10') { Txt $t 'ink' 344 (82 + 28 * $k) 16 150 'Bahnschrift' 'Regular' 'Near'; $k++ }; Line 'ink' 344 210 490 210 2; Txt '47.83' 'ink' 490 246 44 0 'Bahnschrift' 'Bold' 'Far'; RBox 'leaf' 334 308 166 66 8; Txt 'PAY' 'foam' 417 342 40 0 'Bahnschrift'
Cell 's_pay' '#0E1417'; Txt '47.83' 'foam' 128 86 66 0 'Bahnschrift'; for ($i = 0; $i -lt 3; $i++) { $q = 34 + 24 * $i; $g.DrawArc((Pn 'leaf' 11), [single]($script:ox + 112 - $q), [single]($script:oy + 220 - $q), [single](2 * $q), [single](2 * $q), -45, 90) }; Txt 'TAP CARD HERE' 'foam' 128 344 26 220 'Bahnschrift'
Cell 's_brew' '#17110D'; Txt 'YOUR CUP' 'brass' 128 34 32 0 'Bahnschrift'; $nm = 'Filter', 'Latte', 'Flat white', 'Cocoa', 'Espresso', 'Hot water'; for ($i = 0; $i -lt 6; $i++) { $x = 12 + 120 * ($i % 2); $y = 62 + 106 * [Math]::Floor($i / 2); RBox '#33241A' $x $y 112 98 10; Cup ($x + 56) ($y + 66) 46 'foam' $false; Txt $nm[$i] 'foam' ($x + 56) ($y + 82) 18 104 'Bahnschrift' 'Regular' }
# ---- signs and fronts
Cell 's_brand' 'pine'; Txt 'GULL & GRAIN' 'foam' 512 100 118 940 'Bahnschrift'; Txt 'COFFEE  -  BAKERY  -  KITCHEN' 'brass' 512 196 42 900 'Bahnschrift' 'Regular'
Cell 's_offer' 'clay'; Txt 'MORNING DEAL' 'foam' 300 96 72 540 'Bahnschrift'; Txt 'coffee + croissant until eleven' 'oat' 300 170 34 540 'Georgia' 'Italic'; Disc 'foam' 700 128 104; Txt '2.95' 'clay' 700 128 82 190 'Bahnschrift'; Cup 900 230 180 'foam'
Cell 's_locker' '#10202A'; RBox 'sea' 16 16 230 224 12; Txt 'PARCELS' 'foam' 131 60 44 210 'Bahnschrift'; Txt 'scan your code' 'foam' 131 100 24 0 'Bahnschrift' 'Regular'; for ($i = 0; $i -lt 64; $i++) { if ($rnd.Next(2)) { Box 'foam' (91 + 10 * ($i % 8)) (134 + 10 * [Math]::Floor($i / 8)) 10 10 } }; for ($i = 0; $i -lt 12; $i++) { RBox '#29404E' (282 + 72 * ($i % 3)) (18 + 56 * [Math]::Floor($i / 3)) 62 48 6; Txt '123456789C0E'.Substring($i, 1) 'foam' (313 + 72 * ($i % 3)) (43 + 56 * [Math]::Floor($i / 3)) 30 0 'Bahnschrift' }
Cell 's_cash' 'navy'; Txt 'CASH' 'foam' 256 90 120 480 'Bahnschrift'; Box 'brass' 40 150 432 5; Txt 'free of charge, day and night' 'foam' 256 196 32 450 'Bahnschrift' 'Regular'
Cell 's_ice' 'sea'; Grad '#2F8C9C' '#BFE3E2' 0 0 1024 256; $ic = 'berry', 'foam', 'crust', 'leaf', 'rose', 'bean'; for ($i = 0; $i -lt 6; $i++) { $x = 610 + 72 * $i; RBox $ic[$i] ($x - 24) (44 + 14 * ($i % 2)) 48 120 22; RBox 'sand' ($x - 7) (162 + 14 * ($i % 2)) 14 52 6 }; Txt 'NORTH PIER' 'foam' 290 90 78 540 'Bahnschrift'; Txt 'ICES FROM THE CREAMERY' 'navy' 290 168 36 540 'Bahnschrift'
# ---- magazine covers
$mg = @(@('MOTOR ROAD', 'berry', 'crust'), @('ANGLER', 'sea', 'moss'), @('HOMESTEAD', 'oat', 'clay'), @('ORBIT', 'ink', 'sea'), @('SLOW FOOD DAYS', 'foam', 'leaf'), @('FAR WALKS', 'moss', 'sand'), @('KNIT + PURL', 'rose', 'plum'), @('PUZZLE WEEK', 'yellow', 'berry'))
for ($i = 0; $i -lt 8; $i++) { $m = $mg[$i]; Cell "s_mag$i" $m[1]; $lt = $m[1] -in 'oat', 'foam', 'yellow', 'rose'; $tc = if ($lt) { 'ink' } else { 'foam' }; Grad $pal[$m[1]] $pal[$m[2]] 0 74 256 266
    switch ($i) {
        0 { Poly 'ink' @(26, 236, 60, 190, 110, 168, 170, 168, 206, 196, 236, 208, 236, 244, 26, 244); Poly 'ice' @(80, 190, 112, 174, 164, 174, 190, 196); foreach ($x in 74, 190) { Disc 'ink' $x 244 25; Disc 'grey' $x 244 13 } }
        1 { Poly 'sand' @(50, 210, 110, 170, 176, 186, 216, 156, 210, 210, 218, 250, 176, 226, 110, 242); Disc 'ink' 84 202 6; Line 'foam' 60 90 66 204 2 }
        2 { Poly 'clay' @(60, 180, 128, 120, 196, 180); Box 'foam' 74 180 108 82; Box 'moss' 114 210 30 52; Box 'crust' 86 196 20 22; Box 'crust' 152 196 20 22 }
        3 { Disc 'crust' 128 196 58; $g.DrawEllipse((Pn 'sand' 9), [single]($script:ox + 30), [single]($script:oy + 176), 196, 42); for ($k = 0; $k -lt 30; $k++) { Disc 'foam' $rnd.Next(256) (80 + $rnd.Next(240)) (1 + $rnd.Next(2)) } }
        4 { Disc 'oat' 128 200 76; Disc 'foam' 128 200 58; Disc 'berry' 112 190 20; Disc 'leaf' 146 184 18; Disc 'crust' 134 220 22 }
        5 { Poly 'pine' @(0, 260, 70, 140, 140, 240, 190, 170, 256, 250, 256, 340, 0, 340); Line 'foam' 60 340 130 262 5; Line 'foam' 130 262 104 220 4 }
        6 { foreach ($q in @(90, 200, 40), @(166, 214, 46), @(130, 160, 34)) { Disc 'plum' $q[0] $q[1] $q[2]; for ($k = 1; $k -lt 4; $k++) { Ring 'rose' $q[0] $q[1] ($q[2] * $k / 4) 3 } } }
        7 { for ($k = 0; $k -lt 36; $k++) { Box $(if (($k * 7) % 5 -lt 2) { 'ink' } else { 'foam' }) (56 + 24 * ($k % 6)) (112 + 24 * [Math]::Floor($k / 6)) 22 22 } }
    }
    Txt $m[0] $tc 128 40 48 240 'Bahnschrift'; Txt 'WINTER ISSUE' $tc 128 72 14 0 'Bahnschrift' 'Regular'; Box 'foam' 14 284 120 14 200; Box 'foam' 14 304 90 10 170; Bars 186 292 54 32 }
# ---- offer cards, coffee bags, the paper cup's print
$pr = @(@('1', 'pine', 'COFFEE', '1.90'), @('2', 'clay', 'WARM ROLL', '5.40'), @('3', 'sea', 'TWO WATERS', '1.80'), @('4', 'plum', 'BERRY CAKE', '2.60'))
foreach ($p in $pr) { Cell "s_promo$($p[0])" $p[1]; Frame 'brass' 12 12 232 316 3; Txt $p[2] 'foam' 128 52 38 210 'Bahnschrift'; switch ($p[0]) { '1' { Cup 128 236 130 'foam' } '2' { Burger 128 180 62 } '3' { foreach ($x in 98, 158) { RBox 'ice' ($x - 20) 120 40 118 10; Box 'foam' ($x - 20) 160 40 34; Box 'navy' ($x - 9) 104 18 16 } } '4' { Poly 'crust' @(64, 226, 192, 226, 192, 160, 64, 190); Poly 'rose' @(64, 190, 192, 160, 192, 144, 64, 176); Disc 'berry' 150 142 14 } }; Txt $p[3] 'brass' 128 286 66 210 'Bahnschrift' }
$bg = @(@('1', 'pine', 'HARBOUR', 'dark roast'), @('2', 'clay', 'LONG ROAD', 'espresso'), @('3', 'oat', 'FIRST LIGHT', 'filter'))
foreach ($b in $bg) { $tc = if ($b[1] -eq 'oat') { 'ink' } else { 'foam' }; Cell "s_bag$($b[0])" $b[1]; Box 'ink' 0 0 256 26 60; Txt 'GULL & GRAIN' $tc 128 58 26 220 'Bahnschrift'; Disc $tc 128 144 52; Poly $b[1] @(92, 156, 128, 124, 164, 156, 150, 150, 128, 142, 106, 150); Txt $b[2] $tc 128 232 38 220 'Bahnschrift'; Txt $b[3] $tc 128 268 24 0 'Georgia' 'Italic'; Txt '250 g' $tc 128 308 22 0 'Bahnschrift' }
Cell 's_cup' 'foam'; Box 'pine' 0 110 256 150; Txt 'GULL & GRAIN' 'foam' 128 168 32 236 'Bahnschrift'; Txt 'coffee' 'brass' 128 212 32 0 'Georgia' 'Italic'
# ---- price tickets on the shelves' edges, packets' labels, little signs
foreach ($q in @('s_tags', 'foam'), @('s_tags2', 'foam')) { Cell $q[0] '#22262A'; for ($i = 0; $i -lt 8; $i++) { $x = 8 + 128 * $i; $deal = ($i * 5 + $q[0].Length) % 7 -eq 0; Box $(if ($deal) { 'yellow' } else { 'foam' }) $x 6 108 52; Box 'ink' ($x + 6) 13 46 5; Box 'ink' ($x + 6) 22 32 4 150; Txt ('{0}.{1}5' -f (1 + $rnd.Next(6)), $rnd.Next(10)) 'ink' ($x + 102) 38 30 0 'Bahnschrift' 'Bold' 'Far'; for ($k = 0; $k -lt 9; $k++) { Box 'ink' ($x + 6 + 4 * $k) 38 (1 + $k % 3) 14 } } }
$sn = @(@('1', 'leaf', 'EGG + CRESS', '3.20'), @('2', 'berry', 'HAM + MUSTARD', '3.60'), @('3', 'crust', 'CHEESE + ONION', '3.40')); foreach ($s in $sn) { Cell "s_sand$($s[0])" 'oat'; Box $s[1] 0 0 256 34; Txt 'MADE HERE' 'foam' 128 18 22 0 'Bahnschrift'; Txt $s[2] 'ink' 128 66 30 236 'Bahnschrift'; Txt $s[3] $s[1] 58 104 32 0 'Bahnschrift'; Bars 150 88 90 30 }
Cell 's_pot1' 'foam'; Box 'berry' 0 0 256 30; Txt 'BERRIES + OATS' 'ink' 128 62 28 236 'Bahnschrift'; Txt '2.40' 'berry' 128 102 34 0 'Bahnschrift'; Cell 's_pot2' 'foam'; Box 'leaf' 0 0 256 30; Txt 'GARDEN SALAD' 'ink' 128 62 28 236 'Bahnschrift'; Txt '3.95' 'moss' 128 102 34 0 'Bahnschrift'
Cell 's_age' 'ink'; Ring 'berry' 60 64 46 9; Txt '18+' 'foam' 60 66 44 0 'Bahnschrift'; Txt 'ASK AT THE TILL' 'foam' 180 64 26 136 'Bahnschrift'; Cell 's_staff' 'ink'; Txt 'STAFF ONLY' 'brass' 128 64 40 230 'Bahnschrift'; Cell 's_temp' '#05080A'; Txt '3.5 C' '#7FE0FF' 128 66 84 0 'Bahnschrift'
Cell 's_wait' 'pine'; Disc 'foam' 128 128 122; Disc 'pine' 128 128 110; Txt 'QUEUE' 'foam' 128 100 58 0 'Bahnschrift'; Txt 'STARTS HERE' 'brass' 128 154 28 0 'Bahnschrift'
Cell 's_deli' 'board'; Txt 'BAKED' 'brass' 128 90 66 0 'Bahnschrift'; Txt 'here, every hour' 'foam' 128 150 28 0 'Georgia' 'Italic'
Cell 's_chalk' 'board'; Txt 'Soup today' 'foam' 256 90 62 0 'Segoe Print' 'Regular'; Txt 'roast tomato' 'brass' 256 190 58 470 'Segoe Print' 'Regular'; Txt 'with seed bread' 'foam' 256 270 44 470 'Segoe Print' 'Regular'; Txt '3.70' 'brass' 256 390 100 0 'Segoe Print'
$cd = @('Croissant', '1.65'), @('Cinnamon knot', '1.95'), @('Berry muffin', '1.95'), @('Seed loaf', '3.80'), @('Carrot cake', '2.60'), @('Oat cookie', '1.30'); for ($i = 0; $i -lt 6; $i++) { Cell "s_card$($i + 1)" 'ink'; Txt $cd[$i][0] 'foam' 128 42 34 236 'Segoe Print' 'Regular'; Txt $cd[$i][1] 'brass' 128 92 44 0 'Bahnschrift' }
$g.ResetClip()
