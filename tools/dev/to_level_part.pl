#!/usr/bin/perl
# A SYSTEM OF THE ENGINE BECOMES THE CITY'S OWN CODE (src/engine/level_code.h; docs/systems/places.md "The level").
#
#   perl tools/dev/to_level_part.pl <Name> <city source> .. [--keep=fn,fn] [--default fn=value] .. [--apply]
#   perl tools/dev/to_level_part.pl Story src/engine/vk_engine/story/story.cpp src/engine/vk_engine/story/lizard_skin.cpp
#
# src/engine/vk_engine/systems/<name>.h keeps what the engine calls, as `virtual .. { }` functions that do nothing (bool: false, a number: 0,
# a pointer: nullptr; another value with --default). What only the named sources call goes to levels/city/code/<name>_city.h, a system
# that inherits from it; the sources go to levels/city/code (git mv) and their <Name>Sys:: becomes <Name>City::. A line
# for levels/city/code/city.cpp is printed. Without --apply: only says what goes where. Variables of the system that the engine's
# other files read are named: give them a function, or keep them (--keep) in the engine's half.
use strict; use warnings; use File::Basename;
my ($name, @src, %keep, %def, $apply);
while (@ARGV) { my $a = shift @ARGV;
    if ($a eq '--apply') { $apply = 1 } elsif ($a =~ /^--keep=(.*)/) { $keep{$_} = 1 for split /,/, $1 } elsif ($a eq '--default') { my ($f, $v) = split /=/, shift @ARGV, 2; $def{$f} = $v }
    elsif (!defined $name) { $name = $a } else { push @src, $a } }
die "to_level_part.pl <Name> <source> ..\n" unless @src;
my ($h) = grep { my $t = slurp($_); $t =~ /using ${name}Sys = / } glob 'src/engine/vk_engine/systems/*.h'; die "no system ${name}Sys\n" unless $h;
my $low = basename($h, '.h'); my %city = map { $_ => 1 } @src;
sub slurp { my $f = shift; local $/; open my $i, '<:raw', $f or die "$f: $!"; my $x = <$i>; $x =~ s/\r\n/\n/g; return $x }
sub spew { my ($f, $x) = @_; open my $o, '>:raw', $f or die "$f: $!"; print $o $x }
my @files = grep { /\.(cpp|h|inl)$/ && !$city{$_} && $_ ne $h } split /\n/, `git ls-files src levels/city/code`;
my %all = map { $_ => slurp($_) } @files;
my $t = slurp($h);
$t =~ /\A(.*?template<> struct VulkanEngine::Sys<${name}SysTag>)( final)? : SysBase \{\n(.*?)\n\};\n(.*)\z/s or die "$h: not a system as engine/systems.h writes them\n";
my ($head, $body, $tail) = ($1, $3, $4);
my (@base, @own, @say); my ($nv, $no) = (0, 0); my @hold;      # (comment lines go with what follows them)
# (a declaration over several lines, and a struct of the system's own, are one piece)
my @piece; my ($open, $cur) = (0, '');
for my $l (split /\n/, $body) {
    $cur = length $cur ? "$cur\n$l" : $l;
    (my $bare = $l) =~ s!//.*!!; my $up = () = $bare =~ /[({]/g; my $dn = () = $bare =~ /[)}]/g; $open += $up - $dn;
    if ($open <= 0) { push @piece, $cur; $cur = ''; $open = 0 }
}
push @piece, $cur if length $cur;
for my $l (@piece) {
    if ($l =~ /^\s*(?:struct|enum class|enum|class|union)\s+(\w+)/) { push @base, @hold, $l; @hold = (); push @say, "    a type of its own, kept for the engine: $1"; next }
    next if $l =~ /^\s*(?:private|public|protected):\s*$/;
    if ($l =~ /\n/) {
        my (@code, @note);
        for my $p (split /\n/, $l) { push @note, $1 if $p =~ m!//\s*(.*?)\s*$!; $p =~ s!\s*//.*!!; $p =~ s/^\s+|\s+$//g; push @code, $p }
        $l = '    ' . join(' ', @code) . (@note ? '      // ' . join(' ', @note) : '');
    }
    if ($l =~ /^\s*(\/\/.*)?$/) { push @hold, $l; next }
    if ($l =~ /^\s*using SysBase::SysBase;/) { push @base, @hold, $l; @hold = (); next }
    if ($l =~ /^\s*(?!using|struct|enum|static)([\w:<>,\s\*&]+?[\s\*&])(\w+)\((.*?)\)\s*(const)?;(.*)$/) {
        my ($ret, $fn, $par, $const, $rest) = ($1, $2, $3, $4 ? ' const' : '', $5); $ret =~ s/\s+$//; $ret =~ s/^\s+//;
        my $n = 0; for (values %all) { $n++ while /\b\Q$fn\E\s*\(/g }
        if ($n || $keep{$fn}) {
            my $v = $def{$fn} // ($ret eq 'void' ? undef : $ret eq 'bool' ? 'false' : $ret =~ /\*$/ ? 'nullptr' : $ret eq 'float' ? '0.0f' : $ret =~ /^(int|uint\w*|size_t)$/ ? '0' : '{}');
            push @say, "    $fn gives `$v` ($ret)" if defined $v && $ret ne 'bool';
            (my $bp = $par) =~ s/((?:const\s+)?[\w:<>\*&\s]+?[\s\*&])(\w+)(\s*=\s*[^,]+)?(?=,|$)/my($a,$c)=($1,$3\/\/''); $c ? "$a\/*$2*\/$c" : do { $a =~ s{\s+$}{}; $a }/ge;
            (my $op = $par) =~ s/\s*=\s*[^,]+//g;
            push @base, @hold, "    virtual $ret $fn($bp)$const " . (defined $v ? "{ return $v; }" : '{}') . $rest;
            push @own, "    $ret $fn($op)$const override;"; $nv++;
        } else { push @own, @hold, "    $ret $fn($par)$const;$rest"; $no++ }
        @hold = (); next
    }
    # a variable (or a type of its own)
    if ($l =~ /\b(\w+)\s*(\[[^\]]*\])?\s*(=[^;]*|\{[^;]*\})?;/) { my $v = $1; my @r = grep { $all{$_} =~ /sys<${name}Sys>\(\)\.\Q$v\E\b/ } @files;
        if (@r || $keep{$v}) { push @base, @hold, $l; push @say, "    the engine reads $v: " . join(' ', map { basename $_ } @r) } else { push @own, @hold, $l } @hold = (); next }
    push @own, @hold, $l; @hold = (); push @say, "    look at: $l";
}
push @own, @hold;
print "$h: $nv functions the engine calls, $no of the city's own\n", map { "$_\n" } @say;
my %free; for my $s (@src) { my $x = slurp($s); while ($x =~ /^(?!static|namespace|template|using|struct|class|enum)[\w:<>\*& ]+?[\s\*&](\w+)\([^;{}]*\)\s*(?:const\s*)?\{/mg) { my $f = $1; my @r = grep { $all{$_} =~ /\b\Q$f\E\s*\(/ } @files; $free{"$f (" . basename($s) . ')'} = join ' ', map { basename $_ } @r[0 .. ($#r > 4 ? 4 : $#r)] if @r } }
print "free functions with a name the engine uses too (the link says which are missed):\n", map { "    $_: $free{$_}\n" } sort keys %free if %free;
exit 0 unless $apply;
mkdir 'levels/city/code';
for my $s (@src) { my $to = 'levels/city/code/' . basename($s); system('git', 'mv', $s, $to) == 0 or die "git mv $s\n";
    my $x = slurp($to); $x =~ s/\b${name}Sys::/${name}City::/g; $x =~ s{#include "engine/vk_engine/systems/$low\.h"}{#include "${low}_city.h"}; spew($to, $x);
    my $c = slurp('CMakeLists.txt'); $c =~ s/^    \Q$s\E\n//m or print "CMakeLists.txt does not name $s\n"; spew('CMakeLists.txt', $c) }
$head =~ s{^// .*New functions and variables of it go here\.$}{// What the engine asks of a level's own code here, and what it gets without one: the city's is levels/city/code/${low}_city.h\n// (how it gets here: engine/level_code.h). What only that code needs goes there, not in this file.}m;
spew($h, "$head : SysBase {\n" . join("\n", @base) . "\n};\n$tail");
spew("levels/city/code/${low}_city.h", "#pragma once\n// The city's own code behind the engine's ${name}Sys (engine/vk_engine/systems/$low.h: what each function is asked): " . join(', ', map { basename $_ } @src) . ".\n#include \"engine/vk_engine/systems/$low.h\"\n\nnamespace vibe {\nusing ${name}City = VulkanEngine::Sys<struct ${name}CityTag>;\n\ntemplate<> struct VulkanEngine::Sys<${name}CityTag> final : ${name}Sys {      // (a member of the engine: it may use its private parts)\n    using ${name}Sys::${name}Sys;\n\n" . join("\n", @own) . "\n};\n} // namespace vibe\n");
print "levels/city/code/city.cpp:\n    #include \"${low}_city.h\"\n    systems::stand_in<${name}Sys, ${name}City>(); ++n;\n";
