#!/usr/bin/perl
# river_reaches.pl <home.streams> <vibe_roadbake.exe> : the big rivers' REACHES (2026-12-31, the owner: "at some parts of the river big sharp
# boulders at both sides, scattered and piled up. Not all places. Also flat parts with lots of stones, sometimes in the centre, sometimes at the
# sides. Also narrow passages with cliff like sides. We need variations"). Which stretch is what follows from the land the river runs through
# (asked of vibe_roadbake --at) and from a hash of the place: narrows only where rock stands over the water on both hands, gravel flats rather
# where the valley is low, boulders below the narrows and where one side is steep, quiet water between. Written into the file as widths
# (water_course.h Run::shape: the shape follows the width) and the word `boulders`; running it again gives the same. Prints the new file.
# pools (2026-12-31, after the owner's picture of a river under a mountain): between these two points the river's even fall is gathered into low
# ledges, three or so points apart, and the water stands level between them (water_course.cpp river_pool, river_sill); both ends keep their level.
# (The brooks choose theirs while the game lays them: water_course.cpp lay_course.)
# Bake the roads again after a change (vibe_roadbake): their signature reads the rivers' points.
use strict; use warnings;
my ($file, $exe) = @ARGV; open my $f, '<', $file or die "no $file"; my @l = <$f>; close $f;
# base: (point, the quiet river's half width) ...; keep: points left alone - falls, the arms' meeting, the viaduct of the road to the old mill,
# the circuit, the gorge under its road, the bay; shaped: Run::shape's x, y; high: the land over the water (m) that makes a narrow passage
my %R = (
  station_river     => { seed => 0,   base => [[0,17.0],[12,20.0],[50,21.9],[204,25.0]], keep => [[88,106],[198,999]], shaped => '19.5 25.5', out => [16,30], high => 12, tight => [8.2,1.5], pools => [1,25] },
  station_north_arm => { seed => 400, base => [[0,8.5],[34,13.6]], keep => [[0,11],[31,99]], shaped => '8.5 13.6', out => [9,17], high => 6, tight => [4.1,0.7] },
  station_south_arm => { seed => 800, base => [[0,8.5],[36,14.0]], keep => [[0,11],[33,99]], shaped => '8.5 14.0', out => [9,17], high => 6, tight => [4.1,0.7] },
);
sub h { my $v = (int($_[0])*2654435761 + int($_[1]//0)*40503 + 977) & 0xffffffff; $v ^= $v >> 15; $v = ($v * 2246822519) & 0xffffffff; $v ^= $v >> 13; ($v >> 8)/16777216 }
for my $name (sort keys %R) {
  my $C = $R{$name}; my @B = @{$C->{base}}; my $sd = $C->{seed};
  my (@p, @at, $in, $head);
  for my $i (0..$#l) { if ($l[$i] =~ /^(?:river|stream) (\S+)/) { $in = $1 eq $name; $head = $i if $in } next unless $in && $l[$i] =~ /^\s+at (\S+) (\S+) (\S+) (\S+)(\s+fall)?/; push @p, [$1,$2,$3,$4,$5 ? ' fall' : '']; push @at, $i; }
  if ($C->{pools}) { my ($a,$b) = @{$C->{pools}}; $p[$_][2] = sprintf('%.2f', $p[$a][2]+($p[$b][2]-$p[$a][2])*($_-$a)/($b-$a)), $p[$_][4] = '' for $a+1..$b-1 }
  my $base = sub { my $i = shift; for my $k (0..$#B-1) { my ($a,$b) = @B[$k,$k+1]; return $a->[1]+($b->[1]-$a->[1])*($i-$a->[0])/($b->[0]-$a->[0]) if $i <= $b->[0] } $B[-1][1] };
  # the land beside each point, over its water: the lower of two places out from the middle, on either hand
  my $tmp = "build/reach_at.txt"; open my $o, '>', $tmp or die;
  for my $i (0..$#p) { my ($a,$b) = ($p[$i?$i-1:0], $p[$i<$#p?$i+1:$i]); my ($dx,$dz) = ($b->[0]-$a->[0],$b->[1]-$a->[1]); my $L = sqrt($dx*$dx+$dz*$dz) || 1;
    for my $s (-1,1) { for my $d (@{$C->{out}}) { printf $o "%.2f %.2f\n", $p[$i][0]-$dz/$L*$s*$d, $p[$i][1]+$dx/$L*$s*$d } } }
  close $o; my @y = map { (split)[2] } `$exe --at $tmp`; @y == 4*@p or die "vibe_roadbake gave " . scalar(@y) . " heights for " . 4*@p;
  my @low = map { my $i = $_; my @v = map { $y[4*$i+$_]-$p[$i][2] } 0..3; my ($l,$r) = ($v[0]<$v[1]?$v[0]:$v[1], $v[2]<$v[3]?$v[2]:$v[3]); [$l<$r?$l:$r, $l>$r?$l:$r] } 0..$#p;
  my @hw = map { $_->[3] } @p; my @word = map { $_->[4] } @p; my @log;
  my $free = sub { my ($a,$b) = @_; for my $k (@{$C->{keep}}) { return 0 if $b >= $k->[0] && $a <= $k->[1] } $a >= 2 };
  for my $i (0..$#p) { $hw[$i] = sprintf '%.1f', $base->($i) if $free->($i,$i) }
  my ($i, $last, $H) = (3, 'quiet', $C->{high});
  while ($i < $#p) {
    my $u = h($i,$sd+1); my $len; my $kind = 'quiet';
    my ($lo, $hi) = (1e9, 0); for my $k ($sd ? ($i+1..$i+3) : ($i+2..$i+6)) { next if $k > $#p; $lo = $low[$k][0] if $low[$k][0] < $lo; $hi += $low[$k][1]/5 }
    if    ($last ne 'narrows' && $lo >= $H && $u < ($sd ? 0.92 : 0.50))                { $kind = 'narrows';  $len = ($sd ? 3 : 4) + int(($sd ? 2 : 4)*h($i,$sd+2)) }      # (an arm is short: its narrows are, too, and it takes nearly every chance)
    elsif ($last ne 'flats' && $u < ($lo < 0.6*$H ? 0.50 : $lo < $H ? 0.34 : 0.72))    { $kind = 'flats';    $len = ($sd ? 4 : 7) + int(($sd ? 3 : 5)*h($i,$sd+3)) }
    elsif ($last ne 'boulders' && ($last eq 'narrows' || $u < 0.86))                   { $kind = 'boulders'; $len = 4 + int(4*h($i,$sd+4)) }
    else { $len = ($sd ? 2 : 4) + int(4*h($i,$sd+5)) }
    if ($sd && $kind =~ /flats|boulders/) {      # (an arm: it ends before the next place for a narrow passage)
      for my $j ($i+2..$i+$len+2) { next if $j+3 > $#p; my ($m) = sort { $a <=> $b } map { $low[$_][0] } $j+1..$j+3; if ($m >= $H) { $len = $j-$i-3; last } }
      $kind = 'quiet', $len = 1 if $len < 2;
    }
    if ($kind ne 'quiet' && !$free->($i-1, $i+$len+2)) { ++$i; $last = 'quiet'; next }
    my $b0 = $base->($i);
    if ($kind eq 'narrows') { $hw[$_] = sprintf '%.1f', $C->{tight}[0] + $C->{tight}[1]*h($_,$sd+6) for $i+1..$i+$len; $hw[$_] = sprintf '%.1f', 0.70*$base->($_) for $i, $i+$len+1; }
    if ($kind eq 'flats')   { $hw[$_] = sprintf '%.1f', $b0*(1.46+0.17*h($_,$sd+7)) for $i+1..$i+$len; $hw[$_] = sprintf '%.1f', 1.22*$base->($_) for $i, $i+$len+1; }
    if ($kind eq 'boulders') { $word[$_] = ' boulders' for $i..$i+$len }
    push @log, sprintf('%s %d-%d', $kind, $i, $i+$len) if $kind ne 'quiet';
    $i += $len + ($kind eq 'quiet' ? 0 : $kind eq 'narrows' ? 2 : ($sd ? 1 : 2) + int(3*h($i,$sd+8))); $last = $kind;
  }
  if ($C->{pools}) {
    my ($a,$b) = @{$C->{pools}}; my (@at_ledge, $sum); my $k = $a+2;
    while ($k <= $b-2) { push @at_ledge, $k; $k += 2 + int(1.99*h($k,$sd+11)) }
    my %w = map { $_ => 0.86+0.28*h($_,$sd+12) } @at_ledge; $sum += $_ for values %w;
    my $creep = 0.03; my $left = $p[$a][2]-$p[$b][2]-$creep*($b-$a-@at_ledge); my $y = $p[$a][2];
    for my $k ($a+1..$b) {
      $y -= exists $w{$k} ? $left*$w{$k}/$sum : $creep;
      if ($k < $b) { $p[$k][2] = sprintf '%.2f', $y; $word[$k] = exists $w{$k} ? ' fall' : ''; $hw[$k] = sprintf '%.1f', $base->($k)*(exists $w{$k} ? 1.04+0.08*h($k,$sd+13) : 1.10+0.16*h($k,$sd+13)) }
    }
    ($word[$a], $word[$b]) = ('', ''); push @log, "pools $a-$b (ledges at @at_ledge, the highest " . (sort map { sprintf "%.2f", $left*$_/$sum } values %w)[-1] . ' m)';
  }
  print STDERR "$name: ", join(', ', @log), "\n";
  $l[$at[$_]] = sprintf("  at %s %s %s %s%s\n", @{$p[$_]}[0..2], $hw[$_], $word[$_]) for 0..$#p;
  my $say = "  shaped $C->{shaped}              # its shape follows its width: walls where it is narrow, bars of stones where it is broad (tools/dev/river_reaches.pl)\n";
  my $after = $l[$head+1] =~ /^\s+shaped/ ? 1 : 0; $after = 2 if $after && $l[$head+2] =~ /^\s+pools/;
  $say .= "  pools $C->{pools}[0] $C->{pools}[1]                    # level pools behind low ledges of rock from this point to that one (the same tool)\n" if $C->{pools};
  splice @l, $head+1, $after, $say;
}
print @l;
