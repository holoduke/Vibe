#!/usr/bin/perl
# to_system.pl <Name> <file.cpp>[,<file.cpp>...] [--only=fn,fn] [--build=<folder>]
#
# Turns the VulkanEngine methods defined in these files into a system of their own (src/engine/systems.h): their declarations go
# from vk_engine.h to vk_engine/systems/<name>.h, `VulkanEngine::fn` becomes `<Name>::fn`, every call elsewhere `sys<Name>().fn`.
#   1  to_system.pl Kites src/engine/vk_engine/places/kites.cpp        moves (several systems may be moved one after the other)
#   2  to_system.pl --fix --build=build_<x>                             the changed files are compiled, and `eng.` goes in wherever the
#      compiler says a member of the engine is used without an object; again until it finds nothing more. What it cannot
#      settle (`this` handed on as the engine, a pointer to a method) is printed: by hand.
# The compiler decides every place: a system is a nested class of the engine, so a name of the engine's is always an ERROR there
# until it says `eng.`; nothing changes its meaning silently.
use strict; use warnings;
my (@a, %o); for (@ARGV) { if (/^--(\w+)(?:=(.*))?$/) { $o{$1} = $2 // 1 } else { push @a, $_ } }
sub rd { open my $f, "<:raw", $_[0] or die "$_[0]: $!"; local $/; my $t = <$f>; close $f; $t }
sub wr { my $f; for (1 .. 40) { last if open $f, ">:raw", $_[0]; undef $f; select undef, undef, undef, 0.05 } $f or die "$_[0]: $!"; print $f $_[1]; close $f }
# comments and strings blanked, same length
sub mask { my $t = shift; $t =~ s{(//[^\n]*|/\*.*?\*/|"(?:[^"\\\n]|\\.)*"|(?<![0-9a-fA-F])'(?:[^'\\\n]|\\.)+')}{my $s = $1; $s =~ s/[^\n]/ /g; $s}gse; $t }
my $H = "src/engine/vk_engine.h";
if ($o{fix}) { fix(); exit }
my ($name, $files) = @a; die "see the top of this file\n" unless $files;
my @cpp = split /,/, $files; $name =~ s{(?<!Sys)$}{Sys}; (my $snake = $name =~ s{Sys$}{}r) =~ s/(?<=[a-z0-9])([A-Z])/_$1/g; $snake = lc $snake;
my %in; for my $p (@cpp) { my $m = mask(rd($p)); $in{$1} = 1 while $m =~ /\bVulkanEngine::([a-z]\w*)\s*\(/g }
if ($o{only}) { my %k = map { $_ => 1 } split /,/, $o{only}; delete @in{grep { !$k{$_} } keys %in} }
my %mine = map { $_ => 1 } @cpp; my @all = grep { /\.(cpp|h|inl)$/ } split /\n/, `git ls-files src/engine src/main.cpp; git ls-files -o --exclude-standard src/engine`;
my %txt; $txt{$_} = rd($_) for grep { -f } @all;
for my $p (@all) { next if $mine{$p} || !$txt{$p}; my $m = mask($txt{$p}); while ($m =~ /\bVulkanEngine::([a-z]\w*)\s*\(/g) { my $n = $1; if (delete $in{$n}) { print "stays in the engine (also in $p): $n\n" } } }
# --- the declarations
my $h = $txt{$H}; my $m = mask($h); my @cut; my %got;
for my $n (sort keys %in) {
    while ($m =~ /\b\Q$n\E\s*\(/g) {
        my $at = $-[0]; my $i = pos($m); my $d = 1; while ($d && $i < length $m) { my $c = substr($m, $i++, 1); $d++ if $c eq '('; $d-- if $c eq ')' }
        my $rest = substr($m, $i, 60); next unless $rest =~ /^(\s*(?:const|noexcept|\s)*;)/; my $e = $i + length $1;
        my $s = $at; $s-- while $s > 0 && substr($m, $s - 1, 1) !~ /[;{}]/;
        my $head = substr($m, $s, $at - $s); if ($head =~ /.*\b(?:public|private)\s*:(?!:)/s) { $s += length $& }
        $s++ while substr($m, $s, 1) =~ /\s/; next if substr($m, $s, $at - $s) =~ /\breturn\b|[=(,]\s*$/ || $s == $at;
        push @cut, [$s, $e, $n]; $got{$n} = 1;
    }
}
for (sort keys %in) { print "stays in the engine (no plain declaration): $_\n" and delete $in{$_} unless $got{$_} }
die "nothing to move\n" unless @cut;
my @decl; my $guard = $m;
for my $c (sort { $b->[0] <=> $a->[0] } @cut) {
    my ($s, $e) = @$c; my $t = substr($h, $s, $e - $s); my $ls = rindex($h, "\n", $s - 1) + 1; my $le = index($h, "\n", $e); my $tail = substr($h, $e, $le - $e);
    my $pre = substr($h, $ls, $s - $ls); my $note = "";
    if ($pre =~ /^\s*$/ && $tail =~ /^\s*(\/\/.*)?$/) {      # its own line(s): with the comment behind it, and the comment lines above
        $note = $1 // ""; $s = $ls; $e = $le + 1; my $above = "";
        while ($s > 0) { my $p = rindex($h, "\n", $s - 2) + 1; my $l = substr($h, $p, $s - $p); last unless $l =~ /^\s*\/\//; $above = $l . $above; $s = $p }
        push @decl, $above . "    $t" . ($note ? "      $note" : "") . "\n"; substr($h, $s, $e - $s) = "";
    } else { push @decl, "    $t\n"; substr($h, $s, $e - $s) = "" }
}
$txt{$H} = $h;
my $hdr = "src/engine/vk_engine/systems/$snake.h"; my $inc = "engine/vk_engine/systems/$snake.h"; my $body = join "", reverse @decl; $body =~ s/[ \t]+\n/\n/g;
if (-f $hdr) { my $t = rd($hdr); $t =~ s/\n\};\n/\n$body};\n/ or die $hdr; wr($hdr, $t) }
else { wr($hdr, "#pragma once\n// " . join(", ", map { s{src/engine/vk_engine/}{}r } @cpp) . ": a system of the engine (engine/systems.h). New functions and variables of it go here.\n#include \"engine/vk_engine.h\"\n\nnamespace vibe {\n\nusing $name = VulkanEngine::Sys<struct ${name}Tag>;\n\ntemplate<> struct VulkanEngine::Sys<${name}Tag> : SysBase {\n    using SysBase::SysBase;\n\n$body};\n\n} // namespace vibe\n") }
# --- the definitions and the calls
my $re = join "|", map { quotemeta } sort { length $b <=> length $a } keys %in; my %members; { my $mm = mask($h); $members{$1} = 1 while $mm =~ /\b([a-z]\w*_)\b\s*(?:[;={\[,])/g }
for my $p (@all) {
    next if !$txt{$p} || $p eq $H; my $t = $txt{$p}; my $k = mask($t); next unless $k =~ /\b(?:$re)\b/; my @ed; my $calls = 0;
    if ($mine{$p}) { push @ed, [$-[1], length("VulkanEngine"), $name] while $k =~ /\b(VulkanEngine)::(?:$re)\s*\(/g }
    # (which class's body a place is in: the last definition at the start of a line above it)
    my @cls; push @cls, [$-[0], $1, $2] while $k =~ /^(?!\s)(?!.*;\s*$)[^\n(=]*?\b(\w+)::~?(\w+)\s*\(/mg;
    my $where = sub { my ($at, $lo, $hi) = ($_[0], 0, scalar @cls); while ($lo < $hi) { my $z = ($lo + $hi) >> 1; if ($cls[$z][0] > $at) { $hi = $z } else { $lo = $z + 1 } } $lo ? @{$cls[$lo - 1]}[1, 2] : ("", "") };
    if ($mine{$p}) { while ($k =~ /(?<![\w.])(?<!->)(?<!::)([a-z]\w*_)\b/g) { my ($at, $w) = ($-[1], $1); next unless $members{$w}; my ($c, $d) = $where->($at); push @ed, [$at, 0, "eng."] if $c eq "VulkanEngine" && $d && $in{$d} } }
    while ($k =~ /(?<!\w)(?<!::)($re)\s*\(/g) {
        my ($at, $w) = ($-[1], $1); my $b = substr($k, $at > 60 ? $at - 60 : 0, $at > 60 ? 60 : $at);
        if ($b =~ /(\w+)\s*(?:\.|->)$/) { next unless $1 =~ /^(?:e|eng|engine|self|vk|this|e_|engine_|en)$/; push @ed, [$at, 0, "sys<$name>()."]; $calls = 1; next }
        next if $b =~ /(?:\bauto|\bbool|\bvoid|\bfloat|\bint|\bvec3|\bmat4)\s*[&*]?\s*$/;
        if ($mine{$p}) { my ($c, $d) = $where->($at); next if $c eq "VulkanEngine" && $in{$d} }
        push @ed, [$at, 0, "sys<$name>()."]; $calls = 1;
    }
    next unless @ed; for (sort { $b->[0] <=> $a->[0] } @ed) { substr($t, $_->[0], $_->[1]) = $_->[2] }
    unless ($t =~ /\Q$inc\E/ || $p =~ /\.inl$/) { $t =~ s/(#include "engine\/vk_engine(?:\/internal)?\.h"[^\n]*\n)/$1#include "$inc"\n/ or $t =~ s/(#include "[^\n]*\n)/$1#include "$inc"\n/ or print "no include placed: $p\n" }
    print "an .inl calls it - include \"$inc\" where it is included: $p\n" if $p =~ /\.inl$/ && $calls;
    $txt{$p} = $t; wr($p, $t);
    print "LOOK: `this` handed on without a type and cast back to the engine - give `&eng` there: $p\n" if $mine{$p} && $k =~ /_cast<(?:const )?VulkanEngine\s*(?:const)?\s*\*>/;
}
wr($H, $h); printf "%s: %d functions -> %s\n", $name, scalar(keys %in), $hdr;

sub fix {
    my $b = $o{build} // "build"; my @ch = grep { /\.cpp$/ } split /\n/, `git diff --name-only HEAD; git ls-files -o --exclude-standard src`; my %obj;
    if ($o{files}) { @ch = split /,/, $o{files} }
    for my $l (split /\n/, `ninja -C $b -t targets all`) { $obj{$2} //= $1 if $l =~ m{^((?:CMakeFiles|tests).*?\.dir[\\/](.*\.cpp)\.obj):} } my %o2; for (keys %obj) { (my $k = $_) =~ s{\\}{/}g; $o2{$k} = $obj{$_} }
    my %left = map { $_ => 1 } grep { $o2{$_} } @ch; my $env = (sort { -M $a <=> -M $b } glob("\"" . ($ENV{LOCALAPPDATA} =~ s{\\}{/}gr) . "/vibe_build_cache/vcvars64_*.txt\""))[0];
    for (split /\r?\n/, rd($env)) { $ENV{$1} = $2 if /^(INCLUDE|LIB|LIBPATH|VC\w+|Windows\w+|UCRT\w+|Universal\w+)=(.*)$/i } $ENV{VIBE_CC} = "on"; my $n = 0; my $root = `cygpath -ma .`; $root =~ s{/?\s*$}{}; my %cmd;
    { my @k = sort keys %left; while (my @p = splice @k, 0, 60) { for my $p (@p) { my $c = (split /\n/, `ninja -C $b -t commands -s "$o2{$p}"`)[-1]; $c =~ s{/Fo\S+}{/Fofix_$n.obj}; $n++; $cmd{$p} = $c } } }
    print scalar(keys %left), " files\n"; my %said; my $jobs = $o{jobs} // 8;
    for my $round (1 .. 60) {
        last unless %left; my @q = sort keys %left; my %pid; my %out; my $i = 0;
        while (@q || %pid) {
            while (@q && keys %pid < $jobs) { my $p = shift @q; my $of = "$b/fix_$i.txt"; $i++; $out{$p} = $of; (my $w = "$root/$b") =~ s{/}{\\}g; (my $wo = "$root/$of") =~ s{/}{\\}g; wr("$of.cmd", "\@cd /d \"$w\"\r\n\@$cmd{$p} > \"$wo\" 2>&1\r\n");
                my $k = fork; if (!$k) { exec "cmd", "//c", (($of . ".cmd") =~ s{/}{\\}gr) or exit 1 } $pid{$k} = $p }
            my $k = wait; last if $k < 0; delete $pid{$k};
        }
        my $done = 0; my $ed = 0;
        for my $p (sort keys %out) {
            my $log = rd($out{$p}); unlink $out{$p}, "$out{$p}.cmd"; my @er = grep { /\berror [CD]\d+/ } split /\r?\n/, $log; if (!@er) { delete $left{$p}; $done++; next }
            my %at; my @o; my (%this, %gone, %need); for (@er) { if (/^(.*?)\((\d+),(\d+)\)\s*: error (C\d+): (.*)$/) { my ($f, $l, $c, $k, $msg) = ($1, $2, $3, $4, $5); $f =~ s{\\}{/}g; $f =~ s{^\Q$root\E/?}{}i; my ($w) = $msg =~ /'(?:[\w:<>]*::)?(\w+)(?:<[^']*>)?'/;
                if ($k =~ /^C(2065|3861|2327|2597|2352|2660)$/ && $w && -f $f) { $at{$f}{$l}{$w}{$c} = 1 } else { push @o, "$f($l,$c) $k $msg"; $gone{$f}{$l}{$1} = 1 if $msg =~ /'(\w+)': is not a member of 'vibe::VulkanEngine(?:::Sys<[^']*)?'/ && -f $f; $this{$f}{$l} = 1 if $k =~ /^C(2664|2672|2440|2665|2280)$/ && -f $f } } else { push @o, $_ } }
            my $did = 0; for my $f (keys %gone) { my $t = rd($f); my @L = split /^/, $t; my %inc;      # (a method another file reaches through a pointer to the engine: E.fn, engine->fn)
                for my $l (keys %{$gone{$f}}) { for my $w (keys %{$gone{$f}{$l}}) { my $o = owner($w) or next; $inc{$o->[1]} = 1 if $L[$l-1] =~ s/(\.|->)\Q$w\E\s*\(/$1sys<$o->[0]>().$w(/g } }
                next unless %inc; $did++; $t = join "", @L; for my $i (keys %inc) { next if index($t, $i) >= 0; $t =~ s/(#include "engine\/vk_engine(?:\/internal)?\.h"[^\n]*\n)/$1#include "$i"\n/ or $t =~ s/(#include "[^\n]*\n)/$1#include "$i"\n/ } wr($f, $t) }
            for my $f (keys %this) { my @L = split /^/, rd($f); my $z = 0; for my $l (keys %{$this{$f}}) { $z++ if $L[$l-1] =~ s/\*this\b/eng/g; $z++ if $L[$l-1] =~ s/([(,]\s*)this\b(?=\s*[,)])/$1&eng/g } wr($f, join "", @L) if $z; $did += $z }
            for my $f (keys %at) { my @L = split /^/, rd($f); my $k = mask(join "", @L); my @K = split /^/, $k;
                for my $l (keys %{$at{$f}}) { for my $w (keys %{$at{$f}{$l}}) { my $o = owner($w); my $put = "eng."; if (!engine_has($w)) { next unless $o; $put = "sys<$o->[0]>()."; $need{$f}{$o->[1]} = 1 } my ($s, $q) = ($L[$l-1], $K[$l-1]); my @pos; push @pos, $-[0] while $q =~ /(?<![\w.])(?<!->)(?<!::)\Q$w\E\b/g;
                    for (reverse @pos) { substr($s, $_, 0) = $put; $did++ } $L[$l-1] = $s; $K[$l-1] = mask($s) } } my $t = join "", @L; for my $i (keys %{$need{$f} // {}}) { next if index($t, $i) >= 0; $t =~ s/(#include "engine\/vk_engine(?:\/internal)?\.h"[^\n]*\n)/$1#include "$i"\n/ or $t =~ s/(#include "[^\n]*\n)/$1#include "$i"\n/ } wr($f, $t) }
            $ed += $did; if (!$did) { print "BY HAND $p:\n"; my $z = 0; for (@o, map { my $f = $_; map { my $l = $_; map { "$f($l) $_ ?" } keys %{$at{$f}{$l}} } keys %{$at{$f}} } keys %at) { last if $z++ > 7; print "   ", substr($_, 0, 230), "\n" } delete $left{$p} }
        }
        print "round $round: $done right, $ed places, ", scalar(keys %left), " files left\n";
    }
    unlink glob "$b/fix_*.obj";
}
my %has; sub engine_has { my $w = shift; if (!%has) { my $m = mask(rd($H)); 1 while $m =~ s{\([^()]*\)}{ }g; $has{$1} = 1 while $m =~ /\b([A-Za-z_]\w*)\b/g } $has{$w} }
my %own; sub owner { if (!%own) { for my $h (glob "src/engine/vk_engine/systems/*.h") { my $t = rd($h); my ($n) = $t =~ /using (\w+) = VulkanEngine::Sys</ or next; my $m = mask($t); (my $inc = $h) =~ s{^src/}{}; while ($m =~ /\b([a-z]\w*)\s*\(/g) { $own{$1} = [$n, $inc] } } } $own{$_[0]} }
