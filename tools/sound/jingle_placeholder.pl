#!/usr/bin/perl
# A PLACEHOLDER start jingle, synthesised (no samples): a sub hit, a six-note motif stated twice, a closing chord.
#   perl tools/sound/jingle_placeholder.pl <variant 1..3> <out.wav>
# It exists so the game's jingle hooks can be heard and tested before a produced tune is in the folder; a produced
# start tune replaces it with `bash tools/sound/make_jingle.sh <tune.wav> <set number>` (which also derives the
# "busted" and "back again" versions from the same audio).
use strict; use warnings;
my ($variant, $out) = @ARGV;
die "usage: jingle_placeholder.pl <1..3> <out.wav>\n" unless defined $out;
my $rate = 48000;
my $beat = 0.6;                                  # 100 bpm
my @root = (146.83, 164.81, 130.81);             # D3, E3, C3: one key a variant
my @bright = (0.55, 0.30, 0.80);                 # how much of the upper partials (the timbre of a variant)
my $v = ($variant - 1) % 3;
my $f0 = $root[$v] * 2;
# the motif in semitones over the root: 0 4 7 9 7 12 (up the major pentatonic, a step back, the octave)
my @motif = (0, 4, 7, 9, 7, 12);
my @len   = (0.5, 0.5, 0.5, 1.0, 0.5, 1.0);      # in beats
my $total = 8.4;
my $n = int($total * $rate);
my @l = (0) x $n; my @r = (0) x $n;

sub note {      # a plucked / synth note: partials with their own decay, a short attack
    my ($t0, $hz, $dur, $amp, $pan) = @_;
    my $i0 = int($t0 * $rate); my $cnt = int(($dur + 0.9) * $rate);
    for (my $i = 0; $i < $cnt && $i0 + $i < $n; ++$i) {
        my $t = $i / $rate;
        my $att = $t < 0.006 ? $t / 0.006 : 1.0;
        my $rel = $t > $dur ? exp(-($t - $dur) / 0.16) : 1.0;
        my $s = 0;
        for my $k (1 .. 5) {
            my $a = ($k == 1 ? 1.0 : $bright[$v] / $k) * exp(-$t * (1.2 + 0.9 * $k));
            $s += $a * sin(6.283185307 * $hz * $k * $t + 0.3 * $k);
        }
        $s *= $amp * $att * $rel;
        $l[$i0 + $i] += $s * (1.0 - $pan) ; $r[$i0 + $i] += $s * $pan;
    }
}
sub sub_hit {   # a deep hit: a sine falling from 90 to 45 Hz
    my ($t0, $amp) = @_;
    my $i0 = int($t0 * $rate); my $ph = 0;
    for (my $i = 0; $i < 1.4 * $rate && $i0 + $i < $n; ++$i) {
        my $t = $i / $rate;
        my $hz = 45 + 45 * exp(-$t / 0.08);
        $ph += 6.283185307 * $hz / $rate;
        my $s = $amp * sin($ph) * exp(-$t / 0.45) * ($t < 0.004 ? $t / 0.004 : 1.0);
        $l[$i0 + $i] += $s * 0.5; $r[$i0 + $i] += $s * 0.5;
    }
}
sub hz { return $f0 * 2 ** ($_[0] / 12); }

for my $rep (0, 1) {
    my $t = $rep * 4 * $beat * 1.0 + 0.02;
    sub_hit($t, 0.9);
    for my $k (0 .. $#motif) {
        note($t, hz($motif[$k]), $len[$k] * $beat * 0.9, 0.34, 0.42);
        note($t, hz($motif[$k] + 12), $len[$k] * $beat * 0.9, 0.12, 0.62) if $rep == 1;      # (the second time an octave on top)
        $t += $len[$k] * $beat;
    }
}
{   # the closing chord: root, third, fifth, octave - let ring
    my $t = 8 * $beat + 0.02;
    sub_hit($t, 1.0);
    my $p = 0.2;
    for my $st (-12, 0, 4, 7, 12) { note($t, hz($st), 1.6, 0.20, $p); $p += 0.15; }
}
# a little room: two quiet echoes
for my $ch (\@l, \@r) {
    for my $d ([0.137, 0.22], [0.291, 0.13]) {
        my $k = int($d->[0] * $rate);
        for (my $i = $n - 1; $i >= $k; --$i) { $ch->[$i] += $d->[1] * $ch->[$i - $k]; }
    }
}
my $peak = 1e-9;
for my $i (0 .. $n - 1) { for my $x ($l[$i], $r[$i]) { $peak = abs($x) if abs($x) > $peak; } }
my $g = 0.89 / $peak;
my $data = '';
for my $i (0 .. $n - 1) {
    my $fade = $i > $n - 0.5 * $rate ? ($n - $i) / (0.5 * $rate) : 1.0;
    $data .= pack('s<s<', int($l[$i] * $g * $fade * 32767), int($r[$i] * $g * $fade * 32767));
}
open(my $fh, '>:raw', $out) or die "cannot write $out\n";
print $fh 'RIFF', pack('V', 36 + length($data)), 'WAVEfmt ', pack('VvvVVvv', 16, 1, 2, $rate, $rate * 4, 4, 16), 'data', pack('V', length($data)), $data;
close($fh);
print "placeholder jingle $variant -> $out (", sprintf('%.1f', $total), " s)\n";
