#!/usr/bin/perl
# river_grade.pl <home.streams> : lays the station river's levels anew (2026-12-25, the owner: "it should not have waterfalls at
# the end. it should be deeper carved and gradually get higher till where it starts"). The main river only: one even
# run from the fork at the mountains' foot down to the sea, no falls (those stay in the two arms, in the mountains). Beside Northbank's
# start straight it keeps 54 m more to the side, so that the deeper valley has room for its bank. Prints the new file.
use strict; use warnings;
my @KEY = ([0,71.0],[1437,60.2],[7600,29.6],[9060,20.3],[9135,19.8],[9400,19.6]);      # (metres down the river, the water's height)
my ($file) = @ARGV; open my $f, '<', $file or die; my @l = <$f>; close $f;
my (@p, $first, $last, $in);
for my $i (0..$#l) { if ($l[$i] =~ /^river (\S+)/) { $in = $1 eq 'station_river' } next unless $in && $l[$i] =~ /^\s+at (\S+) (\S+) (\S+) (\S+)/; $first //= $i; $last = $i; push @p, [$1,$2,$3,$4]; }
my $n = @p; my @q;
sub ss { my $t = shift; $t = $t<0?0:$t>1?1:$t; $t*$t*(3-2*$t) }
for my $i (0..$n-1) { my ($a,$b) = ($p[$i?$i-1:0], $p[$i<$n-1?$i+1:$i]); my ($dx,$dz) = ($b->[0]-$a->[0], $b->[1]-$a->[1]); my $L = sqrt($dx*$dx+$dz*$dz);
  my $k = 54*ss(($i-198)/9)*ss((227-$i)/10); push @q, [$p[$i][0]-$dz/$L*$k, $p[$i][1]+$dx/$L*$k, $p[$i][3]]; }
my @d; for my $i (0..$n-2) { my @c = map { $q[$_<0?0:$_>$n-1?$n-1:$_] } ($i-1,$i,$i+1,$i+2); for my $s (0..19) { my $t = $s/20;
  push @d, [map { my $j=$_; 0.5*(2*$c[1][$j]+($c[2][$j]-$c[0][$j])*$t+(2*$c[0][$j]-5*$c[1][$j]+4*$c[2][$j]-$c[3][$j])*$t**2+(3*$c[1][$j]-$c[0][$j]-3*$c[2][$j]+$c[3][$j])*$t**3) } 0..2]; } }
push @d, $q[-1]; my @s = (0); push @s, $s[-1]+sqrt(($d[$_][0]-$d[$_-1][0])**2+($d[$_][1]-$d[$_-1][1])**2) for 1..$#d;
my $T = $s[-1]; my $m = int($T/36+.5); my @o; my $j = 0; my $scale = 1;
for my $i (0..$m) { my $w = $T*$i/$m; $j++ while $j < $#s-1 && $s[$j+1] < $w; my $t = ($w-$s[$j])/($s[$j+1]-$s[$j]); my @v = map { $d[$j][$_]*(1-$t)+$d[$j+1][$_]*$t } 0..2;
  my $sea = $w - ($T-9206); my $x = $w < 7000 ? $w : 7000 + ($w-7000)*(9206-7000)/($T-7000);      # (the levels by the old length: the shift is some metres longer)
  my $k = 0; $k++ while $k < $#KEY-1 && $KEY[$k+1][0] < $x; my $z = $KEY[$k][1]+($KEY[$k+1][1]-$KEY[$k][1])*($x-$KEY[$k][0])/($KEY[$k+1][0]-$KEY[$k][0]);
  my $hw = $v[2]; $hw = 19 if $hw < 19 && $x > 8000; push @o, sprintf("  at %.1f %.1f %.2f %.1f\n", $v[0], $v[1], $z, $hw); }
splice @l, $first, $last-$first+1, @o; print @l;
