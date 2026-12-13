#!/usr/bin/perl
# build_times.pl [<build folder>] [<how many>] [<skip first N log lines>]      (docs/ARCHITECTURE.md "Build speed, third round")
#
#   perl tools/dev/build_times.pl                 build\ : where the time of everything Ninja built there went
#   perl tools/dev/build_times.pl build_ai 40     build_ai\ : the 40 slowest steps
#
# Reads <folder>/.ninja_log (Ninja writes one line per finished step: start, end in ms). Prints the time summed
# per library / dependency / shaders / links, then the slowest steps. The times are wall time of each step, so
# on a busy machine they are long; the ORDER is what to read.
#   A file that takes more than ~30 s to compile holds a function the optimiser chokes on: cut it into real
#   functions or with vibe::fn_part (engine/fn_part.h); until then it can go on VIBE_HUGE_FN_FILES (CMakeLists.txt).
#   `/d2cgsummary` added to its compile names the function ("Anomalistic Compile Times").
# A step that ran more than once is counted with its LAST run. With a compiler-cache hit a step is a file copy
# (tenths of a second): to see real compile times, read the log of a build made with SCCACHE_RECACHE=1.
use strict;
my ($dir, $top, $since) = @ARGV; $dir ||= 'build'; $top ||= 25; $since ||= 0;
my $f = -d $dir ? "$dir/.ninja_log" : $dir;
open my $h, '<', $f or die "no $f\n"; my %last; my $n = 0;
while (<$h>) { next if /^#/; $n++; next if $n <= $since; chomp; my ($s, $e, $m, $o) = split /\t/; next unless defined $o;
  next if $o =~ m{^[A-Za-z]:[/\\]};            # (a custom command's output is logged twice: by its relative and its full name)
  $last{$o} = [$s, $e]; }
die "nothing in $f\n" unless %last;
my ($min, $max, %grp, $tot) = (1e18, 0);
for my $o (keys %last) { my ($s, $e) = @{$last{$o}}; my $d = ($e - $s) / 1000; $tot += $d; $min = $s if $s < $min; $max = $e if $e > $max;
  my $g = 'other';
  if ($o =~ /\.spv$/) { $g = 'shaders' } elsif ($o =~ /\.(exe|lib|dll)$/) { $g = 'links and libraries' }
  elsif ($o =~ m{_deps/([^/]+?)-build}) { $g = "dependency: $1" } elsif ($o =~ m{CMakeFiles/([^/]+)\.dir}) { $g = $1 }
  $grp{$g}[0] += $d; $grp{$g}[1]++; }
printf "%d steps, %.0f s from the first start to the last end, %.0f s summed over the steps\n", scalar(keys %last), ($max - $min) / 1000, $tot;
printf "  %-34s %8.1f s %5d steps\n", $_, @{$grp{$_}} for sort { $grp{$b}[0] <=> $grp{$a}[0] } keys %grp;
print "the slowest steps:\n";
my @s = sort { ($last{$b}[1] - $last{$b}[0]) <=> ($last{$a}[1] - $last{$a}[0]) } keys %last;
printf "%8.1f s  %s\n", ($last{$_}[1] - $last{$_}[0]) / 1000, $_ for @s[0 .. ($top < @s ? $top - 1 : $#s)];
