#!/usr/bin/perl
# fn_parts.pl <file.cpp> <function name> [<min lines, default 30>] [--level=2] [--apply]
#                                                         (docs/ARCHITECTURE.md "Build speed, fourth round")
#
# Finds the stretches of a long function that can become vibe::fn_part pieces (engine/fn_part.h) WITHOUT reading the
# function: a compound statement (`if (...) {`, `for (...) {`, `while (...) {`, `{`, with every `else` that belongs
# to it) scopes its own locals, and can only be left by `return` / `goto` - or, inside a loop, `break` / `continue`.
# One that holds no `return` / `goto` is wrapped as it stands:
#       vibe::fn_part([&] {
#       <the statement, untouched>
#       });
# Without --apply it only lists them.
#   --level=1 (default): the statements of the function itself (lines indented by 4).
#   --level=2: the statements inside the function's loops and blocks (indented by 8) - for a function that is one
#              long loop. A `break` / `continue` that would leave such a piece does not compile inside the lambda
#              ("illegal break"): the compiler finds those, take that piece out again.
# The function is found by `<name>(` on a line that starts in column 0 (its head may run on; the body opens with a `{`
# at the end of a line); its end is the next `}` in
# column 0. Left alone on purpose: a statement whose head runs over several lines, anything with a `return` that is
# not inside a lambda written on the same line (a `return` in a lambda that spans lines: cut by hand), `goto`,
# `__try`, `alloca`.
# When to use it: `/d2cgsummary` names a function that takes seconds to optimise (tools/dev/build_times.pl finds the
# file). A piece costs one call at run time; a loop that runs per vertex / texel belongs in ONE piece, whole.
use strict;
my ($file, $fn, @rest) = @ARGV;
my $apply = grep { $_ eq '--apply' } @rest;
my ($min) = grep { /^\d+$/ } @rest; $min ||= 30;
my ($level) = map { /^--level=(\d)$/ ? $1 : () } @rest; $level ||= 1;
my $in = ' ' x (4 * $level);
die "usage: fn_parts.pl <file.cpp> <function name> [<min lines>] [--level=2] [--apply]\n" unless $file && $fn;
open my $h, '<', $file or die "no $file\n"; my @l = <$h>; close $h;
my ($b, $e);
for my $i (0 .. $#l) {
    next unless $l[$i] =~ /^\S.*\b\Q$fn\E\s*\(/;
    for my $k ($i .. $i + 6) {                 # (the head may run over a few lines; a `;` first: a declaration)
        last if $k > $#l || $l[$k] =~ /;\s*(\/\/.*)?$/;
        if ($l[$k] =~ /\{\s*(\/\/.*)?$/) { $b = $k; last; }
    }
    last if defined $b;
}
die "$fn: no definition found in $file\n" unless defined $b;
for my $i ($b + 1 .. $#l) { if ($l[$i] =~ /^\}/) { $e = $i; last; } }

# Does this line hold a `return` that would leave the function? Not one inside a lambda written on the same line
# (`auto f = [&](int a) { return a * 2; };`): there the return sits inside braces opened after the lambda's `[..]`.
sub leaves {
    my ($s) = @_;
    while ($s =~ /\breturn\b/g) {
        my $before = substr($s, 0, $-[0]);
        return 1 unless $before =~ /.*(\[[^\[\]]*\]\s*(?:\([^()]*(?:\([^()]*\)[^()]*)*\))?\s*(?:mutable\s*)?(?:->\s*[\w:<>\s\*&]+?)?\s*\{)(.*)$/s;
        my $inl = $2; my $open = () = $inl =~ /\{/g; my $close = () = $inl =~ /\}/g;
        return 1 if $close > $open;           # (the lambda was closed again before this return)
    }
    return 0;
}

my @parts; my $i = $b + 1;
while ($i < $e) {
    if ($l[$i] =~ /^${in}(?:if\b|for\b|while\b).*\{\s*(\/\/.*)?$/ || $l[$i] =~ /^${in}\{\s*(\/\/.*)?$/) {
        my $j = $i + 1; my $ok = 1;
        while (1) {
            $j++ while $j < $e && $l[$j] !~ /^${in}\}/;
            last if $j >= $e;
            if ($l[$j] =~ /^${in}\}\s*else\b.*\{\s*(\/\/.*)?$/) { $j++; next; }          # (`} else {`, `} else if (...) {`: the chain goes on)
            $ok = 0 unless $l[$j] =~ /^${in}\}\s*(\/\/.*)?$/;                             # (`} while (...);`, `} else x;` ...: not ours)
            last;
        }
        if ($j < $e) {
            my $k = $j + 1; $k++ while $k < $e && $l[$k] =~ /^\s*(\/\/.*)?$/;
            $ok = 0 if $l[$k] =~ /^${in}else\b/;
            my $body = join '', @l[$i .. $j];
            (my $code = $body) =~ s{//[^\n]*}{}g;
            my $why = '';
            $why = 'return' if grep { leaves($_) } split /\n/, $code;
            $why ||= 'goto' if $code =~ /\bgoto\b/;
            # (the statement's end is found by its indent: where the source is indented otherwise, the braces do not add up)
            (my $bare = $code) =~ s/"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)+'//g;
            my $opens = () = $bare =~ /\{/g; my $closes = () = $bare =~ /\}/g;
            $why ||= 'indented oddly' if $opens != $closes;
            $why ||= 'seh / alloca' if $code =~ /\b(__try|_alloca|alloca|va_start)\b/;
            $why ||= 'already a part' if $l[$i - 1] =~ /fn_part/ || $l[$i] =~ /fn_part/;
            $why ||= 'an else follows' unless $ok;
            push @parts, [$i, $j, $why] if $j - $i + 1 >= $min;
            $i = $j + 1; next;
        }
    }
    $i++;
}
printf "%s %s: lines %d-%d (%d)\n", $file, $fn, $b + 1, $e + 1, $e - $b + 1;
my $n = 0;
for my $p (@parts) { my ($i, $j, $why) = @$p; (my $head = $l[$i]) =~ s/^\s+|\s+$//g;
    printf "  %5d-%-5d %4d lines  %-16s %s\n", $i + 1, $j + 1, $j - $i + 1, $why ? "LEFT ($why)" : 'part', substr($head, 0, 90); $n++ unless $why; }
exit 0 unless $apply && $n;
my $nl = $l[$b] =~ /\r\n$/ ? "\r\n" : "\n";
for my $p (reverse @parts) { my ($i, $j, $why) = @$p; next if $why;
    splice @l, $j + 1, 0, "${in}});$nl"; splice @l, $i, 0, "${in}vibe::fn_part([&] {$nl"; }
unless (grep { /#include "engine\/fn_part\.h"/ } @l) {
    my $last = -1; for my $k (0 .. $b) { $last = $k if $l[$k] =~ /^#include "/; }
    die "no #include to put fn_part.h after\n" if $last < 0;
    splice @l, $last + 1, 0, "#include \"engine/fn_part.h\"$nl";
}
open my $o, '>', $file or die; binmode $o; print $o @l; close $o;
print "  $n part(s) made\n";
