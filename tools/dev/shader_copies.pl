#!/usr/bin/perl
# shader_copies.pl <shaders/source> [-D...] [function ...] [n=<lines>]: what a shader is made of. A function is pasted into the
# compiled shader at every call, so its size is its instructions x the copies of it. Compiles without the optimiser and lists,
# for main (or the functions named), what each call brings in: instructions in all, how many calls, the name.
#   perl tools/dev/shader_copies.pl shaders/terrain_raymarch.frag -DVIBE_HIT=1 -DVIBE_PATCHES_ONLY=1
#   perl tools/dev/shader_copies.pl shaders/cube.frag -DVIBE_GBUFFER_ONLY=1 road_mesh_surface
# The defines of each compiled shader: tools/cmake/shaders.cmake. docs/systems/build-and-release.md, "Shader size".
use strict; use warnings; no warnings 'recursion';
my $src = shift or die "shader_copies.pl <source> [-D...] [function ...]\n";
my ($n, @defs, @want) = (24);
for (@ARGV) { if (/^-D/) { push @defs, $_ } elsif (/^n=(\d+)/) { $n = $1 } else { push @want, $_ } }
@want = ('main') unless @want;
my ($bin) = sort { $b cmp $a } glob('C:/VulkanSDK/*/Bin');
$bin = "$ENV{VULKAN_SDK}/Bin" if $ENV{VULKAN_SDK};
my $out = "build/shader_copies.$$.spv";
system("$bin/glslc", '--target-env=vulkan1.4', '-O0', '-g', '-Ishaders', @defs, $src, '-o', $out) == 0 or die "it does not compile\n";
my (%name, %own, %calls, %full, $fn);
open my $d, '-|', "$bin/spirv-dis", '--no-color', $out or die;
while (<$d>) {
    if (/OpName (%\S+) "([^("]*)/) { $name{$1} = $2 }
    elsif (/^\s*(%\S+) = OpFunction /) { $fn = $1 }
    elsif ($fn && !/OpLine|OpNoLine/) { ++$own{$fn}; ++$calls{$fn}{$1} if /OpFunctionCall %\S+ (%\S+)/ }
}
close $d; unlink $out;
sub full { my $f = shift; $full{$f} //= do { my $s = $own{$f} // 0; $s += $calls{$f}{$_} * full($_) for keys %{ $calls{$f} }; $s } }
for my $w (@want) { for my $f (grep { ($name{$_} // '') eq $w } keys %own) {
    printf "%s: %d instructions, %d its own\n", $w, full($f), $own{$f};
    my @c = sort { $calls{$f}{$b} * full($b) <=> $calls{$f}{$a} * full($a) } keys %{ $calls{$f} };
    printf "%9d %4d x %s\n", $calls{$f}{$_} * full($_), $calls{$f}{$_}, $name{$_} // $_ for @c[0 .. ($#c < $n - 1 ? $#c : $n - 1)];
} }
