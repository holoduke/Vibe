# selftest.ps1 <vibe_cc.exe> : the compile cache against two small trees with the same files (docs: build-and-release.md "Build speed").
# Run it after a change of vibe_cc.cpp. Needs the compiler's environment (kept by build.ps1). A few seconds; its own store in %TEMP%.
param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = "Continue"
$c = Get-ChildItem "$env:LOCALAPPDATA\vibe_build_cache\vcvars64_*.txt" | Sort-Object LastWriteTime | Select-Object -Last 1
foreach ($l in [IO.File]::ReadAllLines($c.FullName)) { $e = $l.IndexOf("=", 1); if ($e -gt 0) { Set-Item "env:$($l.Substring(0,$e))" $l.Substring($e + 1) } }
$Exe = (Resolve-Path $Exe).Path
$top = Join-Path $env:TEMP "vibe_cc_selftest"; if (Test-Path $top) { Remove-Item -Recurse -Force $top }
$env:VIBE_CC_DIR = "$top\store"; $bad = 0
function Put($p, $t) { New-Item -ItemType Directory -Force (Split-Path $p) | Out-Null; [IO.File]::WriteAllText($p, $t); (Get-Item $p).LastWriteTime = (Get-Date).AddSeconds(-30) }
function Check($what, $ok) { if ($ok) { "ok    $what" } else { "WRONG $what"; $script:bad++ } }
function LastMark { $s = [IO.File]::ReadAllText("$top\store\stats"); $s.Substring($s.Length - 1) }
foreach ($t in "one", "two") {
    Put "$top\$t\src\pch.h" "#pragma once`n#include <vector>`n#include <string>`n"
    Put "$top\$t\b\_deps\gen.h" "#ifndef GEN`n#define GEN 1`n#endif`n"
    Put "$top\$t\src\a.h" "#pragma once`ninline int a() { return 3; }`n"
    Put "$top\$t\src\a.cpp" "#include `"a.h`"`nint f() { int unused; std::vector<int> v(5); return a() + (int)v.size(); }`n"
    Put "$top\$t\src\where.cpp" "const char* where() { return VIBE_WHERE; }`n"
    Put "$top\$t\src\main.cpp" "#include <cstdio>`n#include <cstring>`nint f(); const char* where();`nint main(int, char** v) { if (strcmp(where(), v[1])) printf(`"where: %s\n`", where()); return strcmp(where(), v[1]) ? 99 : f(); }`n"
    $slash = "$top/$t/src/pch.h" -replace '\\', '/'
    Put "$top\$t\b\pch.hxx" "#pragma system_header`n#include <gen.h>`n#include `"$slash`"`n"; Put "$top\$t\b\pch.cxx" "/* */`n"
}
function RunCc($t, $src, $more) {
    Push-Location "$top\$t\b"; $r = "$top/$t" -replace '\\', '/'
    $o = [IO.Path]::GetFileNameWithoutExtension($src) + ".obj"
    $out = & $Exe --root $r --build "$r/b" -- cl.exe /nologo /TP "-DVIBE_WHERE=\`"$r\`"" "-I$top\$t\src" "-I$top\$t\b\_deps" /std:c++20 /EHsc /O2 /Z7 /MD /W4 @more /showIncludes "/Fo$o" "/Fdx.pdb" /FS -c "$top\$t\$src" 2>&1 | Out-String
    $script:rc = $LASTEXITCODE; Pop-Location; return $out
}
function MakePch($t) { $r = "$top/$t/b/pch" -replace '\\', '/'; RunCc $t "b\pch.cxx" @("/Yc$r.hxx", "/Fp$r.pch", "/FI$r.hxx") }
function Obj($t, $n) { $r = "$top/$t/b/pch" -replace '\\', '/'; RunCc $t "src\$n.cpp" @("/Yu$r.hxx", "/Fp$r.pch", "/FI$r.hxx") }
function LinkRun($t) { Push-Location "$top\$t\b"; & link /nologo /DEBUG /OUT:t.exe a.obj where.obj main.obj pch.obj | Out-Host; & .\t.exe ("$top/$t" -replace '\\', '/') | Out-Host; $r = $LASTEXITCODE; Pop-Location; return $r }

$o = MakePch one; Check "the first tree makes the header" ($rc -eq 0 -and (LastMark) -eq "m"); Check "its note names the tree's pch.h" ($o -match [regex]::Escape("$top\one\src\pch.h"))
$o = MakePch two; Check "the second tree gets it" ($rc -eq 0 -and (LastMark) -eq "h"); Check "and ITS generated header" ($o -match [regex]::Escape("$top\two\b\_deps\gen.h")); Check "its note names ITS pch.h" ($o -match [regex]::Escape("$top\two\src\pch.h") -and $o -notmatch "\\one\\")
$o1 = Obj one a; Check "a.cpp made" ($rc -eq 0 -and (LastMark) -eq "m")
$o2 = Obj two a; Check "a.cpp taken in the other tree" ($rc -eq 0 -and (LastMark) -eq "h"); Check "with that tree's header paths" ($o2 -match [regex]::Escape("$top\two\src\a.h") -and $o2 -notmatch "\\one\\"); Check "and the warning" ($o1 -match "C4101" -and $o2 -match "C4101")
foreach ($t in "one", "two") { $null = Obj $t where; Check "where.cpp, which has the tree's folder in it, made for $t" ((LastMark) -eq "m"); $null = Obj $t main }
Check "main.cpp taken" ((LastMark) -eq "h")
Check "one links and runs" ((LinkRun one) -eq 8); Check "two links and runs" ((LinkRun two) -eq 8)
Put "$top\two\src\a.h" "#pragma once`ninline int a() { return 4; }`n"; $null = Obj two a; Check "a changed header: made" ((LastMark) -eq "m"); Check "and seen in the program" ((LinkRun two) -eq 9)
$null = Obj one a; Check "the unchanged tree: still taken" ((LastMark) -eq "h"); Check "with the old answer" ((LinkRun one) -eq 8)
Put "$top\two\src\a.h" "#pragma once`ninline int a() { return 3; }`n"; $null = Obj two a; Check "changed back: taken" ((LastMark) -eq "h"); Check "with the old answer again" ((LinkRun two) -eq 8)
Get-ChildItem "$top\store" -Recurse -Filter *.o | ForEach-Object { $b = [IO.File]::ReadAllBytes($_.FullName); $b[[int]($b.Length / 2)] = $b[[int]($b.Length / 2)] -bxor 255; [IO.File]::WriteAllBytes($_.FullName, $b) }
$null = Obj two a; Check "a damaged store: made again" ((LastMark) -eq "m"); Check "and right" ((LinkRun two) -eq 8)
Put "$top\two\src\a.cpp" "int f() { return oops; }`n"; $o = Obj two a; Check "an error is an error" ($rc -ne 0 -and $o -match "C2065"); $null = Obj two a; Check "every time" ($rc -ne 0)
Put "$top\two\src\a.cpp" "const char* f2() { return __DATE__; } int f() { return 1; }`n"; $null = Obj two a; $null = Obj two a; Check "a file with the date in it is never taken" ((LastMark) -eq "m")
Put "$top\two\src\pch.h" "#pragma once`n#include <vector>`n#include <string>`n#include <map>`n"; $null = MakePch two; Check "a changed pch.h: a new shared header" ((LastMark) -eq "m"); $null = Obj two main; Check "and its files are made again" ((LastMark) -eq "m")
$null = MakePch one; Check "the other tree keeps the old one" ((LastMark) -eq "h")
Put "$top\one\b\_deps\gen.h" "#ifndef GEN`n#define GEN 2`n#endif`n"; $null = MakePch one; Check "another generated header: a new shared header" ((LastMark) -eq "m")
if ($bad) { "$bad WRONG"; exit 1 } else { Remove-Item -Recurse -Force $top; "all right"; exit 0 }
