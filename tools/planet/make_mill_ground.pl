# The old mill's own ground (assets/sectors/old-mill): a hill with a path winding three times round it to the top, and a stepped
# bowl on the other side, as a 16-bit grey picture 1,100 m across, north up, black = -14 m and white = +58 m. Then
#   perl tools/planet/make_mill_ground.pl > mill_ground.pgm
#   build/vibe_sectors ground assets/sectors/old-mill mill_ground.pgm 1100 -14 58
use strict; use warnings;
my ($n, $across, $lo, $hi) = (1100, 1100, -14, 58);
my $pi = 3.14159265358979;
sub sm { my $t = shift; $t = $t < 0 ? 0 : $t > 1 ? 1 : $t; $t * $t * (3 - 2 * $t) }
# the hill: the path's ring k at an angle lies at radius R0 .. R1, height 0 .. H; between two rings a slope
my ($hx, $hz, $H, $R0, $R1, $turns, $w) = (205, -235, 58, 150, 15, 3, 2.6);
sub hill {
    my ($x, $z) = @_;
    my $r = sqrt($x * $x + $z * $z);
    return 0 if $r > $R0 + 60;
    my $a = atan2($x, $z); $a += 2 * $pi if $a < 0; $a /= 2 * $pi;      # (it starts in the south and climbs by the east)
    my $ring = sub { my $s = ($a + $_[0]) / $turns; ($s < 0 || $s > 1) ? () : ($R0 + ($R1 - $R0) * $s, $H * $s) };
    my ($ro, $ho) = ($R0 + 60, 0);                                       # what lies outside
    for my $k (0 .. $turns) {
        my @q = $ring->($k);
        @q = ($R1 - $w, $H) unless @q;                                   # (inside the last ring: the top)
        my ($ri, $h) = @q;
        if ($k == 0) { $ro = $ri + 4 + 2.0 * $h; $ro = $R0 + 60 if $ro > $R0 + 60 }
        return $ho if $r > $ro - ($k ? $w : 0) && $k;
        if ($r > $ri + $w) { my $t = ($ro - ($k ? $w : 0) - $r) / ($ro - ($k ? $w : 0) - $ri - $w); return $ho + ($h - $ho) * sm($t) }
        return $h if $r > $ri - $w;
        ($ro, $ho) = ($ri, $h);
    }
    return $H;
}
# the bowl: five steps down, open to the mill
sub bowl {
    my ($x, $z) = @_;
    my $d = sqrt(($x / 1.25) ** 2 + $z * $z) / 105;
    return 0 if $d > 1;
    my $f = (1 - $d) * 6.5; $f = 5 if $f > 5;
    my $i = int($f);
    return -2.6 * ($i + sm(($f - $i) * 2.6));
}
binmode STDOUT;
print "P5\n$n $n\n65535\n";
for my $j (0 .. $n - 1) {
    my $z = (($j + 0.5) / $n - 0.5) * $across; my @row;
    for my $i (0 .. $n - 1) {
        my $x = (($i + 0.5) / $n - 0.5) * $across;
        my $h = hill($x - $hx, $z - $hz) + bowl($x + 250, $z - 70);
        push @row, int(($h - $lo) / ($hi - $lo) * 65535 + 0.5);
    }
    print pack('n*', @row);
}
