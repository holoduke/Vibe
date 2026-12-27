# Build the game. Works from a plain PowerShell: it loads the MSVC environment itself.
#
#   ./build.ps1                       dev build -> build\          (daily work; also `-Config Release`)
#   ./build.ps1 -Ship                 ship build -> build_ship\    (whole-program optimisation; a release)
#   ./build.ps1 -Ship -Pgo instrument / -Pgo use   the two steps of tools/perf/pgo.sh
#   ./build.ps1 -Config Debug         debug build -> build_debug\
#   ./build.ps1 -Name <agent>         a dev build of your own -> build_<agent>\   (what `build/trshot/bld.sh <agent>` calls:
#                                     no queue behind the shared build\; the fetched dependencies, the compiler cache
#                                     and the shader cache are shared with every other folder)
#   ./build.ps1 -Clang                dev build with clang-cl + lld-link -> build_clang\   (timing analysis; see docs)
#   -Clean   wipe that build folder first        -Test   run the unit tests after the build
#   -FreshEnv   run vcvars64.bat again instead of reading what it set from the cache (after a compiler update that
#               kept its folder name; normally the cache notices a new compiler or SDK itself)
#   -Target a,b   build only these targets (default: everything, tests and tools included)
#
# Each kind has its own folder, so switching kind never rebuilds or deletes another one.
# The same configurations are in CMakePresets.json (dev / ship / ship-pgo-instrument / ship-pgo / debug);
# what the flags are and why: the top of CMakeLists.txt and docs/ARCHITECTURE.md "Build setup".
param(
    [string]$Config = "Release",
    [switch]$Ship,
    [string]$Name = "",
    [switch]$Clang,
    [ValidateSet("off", "instrument", "use")][string]$Pgo = "off",
    [switch]$Clean,
    [switch]$Test,
    [switch]$FreshEnv,
    [string[]]$Target
)

$ErrorActionPreference = "Stop"

$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found at $vcvars" }

# A copy-only Vulkan SDK lives alongside older versions. Select the tested
# SDK for this build process without changing the user or system settings.
$env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" +
            [Environment]::GetEnvironmentVariable("Path", "User")
$env:VULKAN_SDK = [Environment]::GetEnvironmentVariable("VULKAN_SDK", "User")
if (-not $env:VULKAN_SDK) { $env:VULKAN_SDK = [Environment]::GetEnvironmentVariable("VULKAN_SDK", "Machine") }

$sdkVersion = [version]'1.4.370.0'
$sdkRoot = "$env:SystemDrive\VulkanSDK"
if ($env:VULKAN_SDK) {
    $sdkPath = $env:VULKAN_SDK.TrimEnd('\','/')
    $current = $null
    if ([version]::TryParse((Split-Path -Leaf $sdkPath), [ref]$current) -and $current -lt $sdkVersion) {
        $sdkRoot = Split-Path -Parent $sdkPath
    } else {
        $sdkRoot = $null
    }
}
if ($sdkRoot) {
    $preferred = Join-Path $sdkRoot $sdkVersion.ToString()
    if ((Test-Path "$preferred\Include\vulkan\vulkan_core.h") -and (Test-Path "$preferred\Lib\vulkan-1.lib") -and
        (Test-Path "$preferred\Bin\glslc.exe") -and (Test-Path "$preferred\Bin\spirv-opt.exe")) {
        $env:VULKAN_SDK = $preferred
    }
}
if ($env:VULKAN_SDK) { $env:Path = "$env:VULKAN_SDK\Bin;$env:Path" }

# vcvars64.bat needs vswhere.exe; the VS Installer dir often isn't in PATH.
$vsInstaller = "C:\Program Files (x86)\Microsoft Visual Studio\Installer"
if (Test-Path $vsInstaller) { $env:Path = "$vsInstaller;$env:Path" }

# Source vcvars64.bat into this PowerShell session. The batch file takes 2 - 3 s, every time, and gives the same
# answer until the compiler or the Windows SDK is updated: what it set is kept in a file outside the tree
# (%LOCALAPPDATA%\vibe_build_cache\vcvars64_<key>.txt; the key: the installed compiler and SDK versions and the
# PATH it started from) and read from there. -FreshEnv, or deleting the file, runs the batch file again.
$envCache = $null
if ($env:LOCALAPPDATA -and -not $FreshEnv) {
    try {
        $vcRoot = Split-Path (Split-Path (Split-Path $vcvars))      # (...\VC)
        $have = @($vcvars, (Get-Item $vcvars).LastWriteTimeUtc.Ticks, $env:Path, $env:VULKAN_SDK)
        $have += @(Get-ChildItem (Join-Path $vcRoot "Tools\MSVC") -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
        $have += @(Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\Include" -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
        $sha = [Security.Cryptography.SHA1]::Create()
        $key = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($have -join "|"))) -replace "-", "").Substring(0, 16)
        $envCache = Join-Path $env:LOCALAPPDATA "vibe_build_cache\vcvars64_$key.txt"
    } catch { $envCache = $null }
}
if ($envCache -and (Test-Path $envCache)) {
    foreach ($line in [IO.File]::ReadAllLines($envCache)) {
        $eq = $line.IndexOf("=", 1)
        if ($eq -gt 0) { Set-Item -Path "env:$($line.Substring(0, $eq))" -Value $line.Substring($eq + 1) -ErrorAction SilentlyContinue }
    }
} else {
    Write-Host "Loading MSVC environment..." -ForegroundColor Cyan
    $before = @{}
    Get-ChildItem env: | ForEach-Object { $before[$_.Name] = $_.Value }
    $changed = New-Object System.Collections.Generic.List[string]
    & cmd /c "`"$vcvars`" && set" | ForEach-Object {
        if ($_ -match "^(.+?)=(.*)$") {
            if ($before[$matches[1]] -cne $matches[2]) { $changed.Add($_) }       # (only what the batch file set or changed)
            Set-Item -Path "env:$($matches[1])" -Value $matches[2] -ErrorAction SilentlyContinue
        }
    }
    if ($envCache -and $env:VCToolsInstallDir) {
        try {
            New-Item -ItemType Directory -Force (Split-Path $envCache) | Out-Null
            $tmp = "$envCache.$PID.tmp"
            [IO.File]::WriteAllLines($tmp, $changed)
            Move-Item -Force $tmp $envCache
        } catch { }
    }
}

$root = $PSScriptRoot
if (-not $root) { $root = (Get-Location).Path }

# Which build: its folder and its CMake settings.
if ($Ship) { $Config = "Release" }
if ($Pgo -ne "off" -and -not $Ship) { throw "-Pgo needs -Ship" }
$kind = "dev"; $dir = "build"
if ($Ship) { $kind = "ship"; $dir = "build_ship" }
elseif ($Config -eq "Debug") { $kind = "debug"; $dir = "build_debug" }
elseif ($Config -ne "Release") { throw "-Config is Release or Debug" }
if ($Name -and ($Ship -or $Config -eq "Debug")) { throw "-Name is a dev build (no -Ship, no Debug)" }
if ($Name -notmatch '^[A-Za-z0-9_]*$') { throw "-Name: letters, digits, _" }
if ($Clang -and $kind -eq "dev") { $dir = "build_clang" }
if ($Name) { $dir = "build_$Name" }
# clang-cl + lld-link: from the PATH, or the folder VIBE_LLVM names, or the place this machine keeps it.
$llvmBin = $null
if ($Clang) {
    $cands = @()
    if ($env:VIBE_LLVM) { $cands += (Join-Path $env:VIBE_LLVM "bin") }
    $cands += @("C:\Users\gillis\dev\tools\llvm\bin", "C:\Program Files\LLVM\bin")
    $onPath = Get-Command clang-cl -ErrorAction SilentlyContinue
    if ($onPath) { $llvmBin = Split-Path $onPath.Source }
    else { foreach ($c in $cands) { if (Test-Path (Join-Path $c "clang-cl.exe")) { $llvmBin = $c; break } } }
    if (-not $llvmBin) { throw "clang-cl not found (PATH, VIBE_LLVM, C:\Program Files\LLVM): https://github.com/llvm/llvm-project/releases" }
    $env:Path = "$llvmBin;$env:Path"
}
$build = Join-Path $root $dir
$shipFlag = "OFF"; if ($Ship) { $shipFlag = "ON" }

if ($Clean -and (Test-Path $build)) {
    Write-Host "Cleaning $build" -ForegroundColor Yellow
    Remove-Item -Recurse -Force $build
}

# Configure when the folder has no CMake cache (a new folder, or a configure that was aborted), or when
# the cache was made for another setting (the profile step of a ship build; a folder from before
# 2026-12-03, when Debug and Release shared build\).
# Read the configuration once per invocation, even when checking multiple options.
$cachePath = Join-Path $build "CMakeCache.txt"
$cacheValues = @{}
if (Test-Path -LiteralPath $cachePath) {
    foreach ($entry in [IO.File]::ReadLines($cachePath)) {
        if ($entry -cmatch '^([^:#/]+):[A-Z_]+=(.*)$') { $cacheValues[$Matches[1]] = $Matches[2] }
    }
}
function Get-Cached([string]$name) { return $cacheValues[$name] }

# Precompiled headers: on in every folder. (Until 2026-12-27 a named folder of the main tree went without, because the
# compiler cache of the time could not take a compile that uses one; tools/dev/vibe_cc can. A folder made that way is
# configured again.)
$wantPch = $null
if ($Name) { $wantPch = "ON" }
$cachedType = Get-Cached "CMAKE_BUILD_TYPE"
# Invalidate the cached headers, import library and shader tools together.
$oldInclude = Get-Cached "Vulkan_INCLUDE_DIR"
$sdkChanged = $env:VULKAN_SDK -and $oldInclude -and
    ([IO.Path]::GetFullPath($oldInclude) -ne [IO.Path]::GetFullPath((Join-Path $env:VULKAN_SDK 'Include')))
$needConfigure = ($null -eq $cachedType) -or $sdkChanged
if (-not $needConfigure) {
    if ($cachedType -ne $Config) { $needConfigure = $true }
    $cachedShip = Get-Cached "VIBE_SHIP"
    if ($Ship -and $cachedShip -ne "ON") { $needConfigure = $true }
    if (-not $Ship -and $cachedShip -eq "ON") { $needConfigure = $true }
    if ($Ship -and (Get-Cached "VIBE_PGO") -ne $Pgo) { $needConfigure = $true }
    if ($wantPch -and (Get-Cached "VIBE_PCH") -ne $wantPch) { $needConfigure = $true }
}

# The shared build folder is built by ONE process at a time (several sessions work in this tree; two
# ninjas in one folder clash on vibe.exe, the logs and the precompiled header). The lock is the folder
# build\trshot\.buildlock - the same one build/trshot/bld.sh takes (it sets VIBE_BUILD_LOCK_HELD and
# calls this script). mkdir = take it, a lock older than 25 minutes is a dead builder's.
# build_ship\ and build_debug\ have no lock.
$lockDir = $null
$heldByCaller = [bool]$env:VIBE_BUILD_LOCK_HELD
# A folder of one's own (build_<name>\) has a lock of its own: build\trshot\.buildlock_<name>.
$lockName = ".buildlock"
if ($dir -ne "build") { $lockName = ".buildlock_" + $dir.Substring(6) }
$locked = ($dir -eq "build" -or $Name -or $Clang)
if ($locked -and -not $heldByCaller) {
    # (called by a bld.sh that does not set the variable: it holds the lock all the same)
    try {
        $id = $PID
        for ($k = 0; $k -lt 6 -and $id; $k++) {
            $pr = Get-CimInstance Win32_Process -Filter "ProcessId=$id" -ErrorAction Stop
            if (-not $pr) { break }
            if ($pr.CommandLine -match 'bld\.sh') { $heldByCaller = $true; break }
            $id = $pr.ParentProcessId
        }
    } catch { }
}
if ($locked -and -not $heldByCaller) {
    $lockDir = Join-Path $root ("build\trshot\" + $lockName)
    New-Item -ItemType Directory -Force (Join-Path $root "build\trshot") | Out-Null
    $waited = 0
    while ($true) {
        try { New-Item -ItemType Directory -Path $lockDir -ErrorAction Stop | Out-Null; Set-Content "${lockDir}_who" $PID; break } catch { }
        $it = Get-Item $lockDir -ErrorAction SilentlyContinue
        if ($it -and ((Get-Date) - $it.LastWriteTime).TotalMinutes -gt 25) {
            Remove-Item $lockDir -Force -ErrorAction SilentlyContinue; continue
        }
        # (a build that was cut off leaves its lock: whose it is stands beside it)
        $who = Get-Item "${lockDir}_who" -ErrorAction SilentlyContinue
        if ($it -and $who -and [math]::Abs(($who.LastWriteTime - $it.CreationTime).TotalSeconds) -lt 5 -and
            -not (Get-Process -Id ([int](Get-Content $who.FullName -TotalCount 1)) -ErrorAction SilentlyContinue)) {
            Remove-Item $lockDir, $who.FullName -Force -ErrorAction SilentlyContinue; continue
        }
        if ($waited -eq 0) { Write-Host "Waiting for another build of $dir\ to finish..." -ForegroundColor Yellow }
        Start-Sleep -Seconds 5; $waited += 5
    }
}
try {

if ($needConfigure) {
    Write-Host "Configuring (${kind}: CMake -> Ninja, $Config, in $dir)" -ForegroundColor Cyan
    # NOTE: splat the CMake args. Inline `-DCMAKE_BUILD_TYPE=$Config` is
    # parsed unreliably by PowerShell when other inline flags are present
    # (the `=` sign confuses argument-mode parsing) - `$Config` ends up
    # passed literally as the string "$Config", and CMake stores that in
    # the cache, which later trips a "$<CONFIG:$Config>" generator-expression
    # error during Generate. Splatting forces each element to be a discrete
    # string argument with `$Config` already expanded.
    $cmakeArgs = @("-S", $root, "-B", $build, "-G", "Ninja",
                   "-DCMAKE_BUILD_TYPE=$Config",
                   "-DVIBE_SHIP=$shipFlag",
                   "-DVIBE_PGO=$Pgo")
    if ($sdkChanged) {
        $cmakeArgs += @("-UVulkan_INCLUDE_DIR", "-UVulkan_LIBRARY", "-UVulkan_GLSLC_EXECUTABLE",
                        "-UVulkan_GLSLANG_VALIDATOR_EXECUTABLE", "-UVIBE_SPIRV_OPT")
    }
    if ($Clang) {
        $cmakeArgs += @("-DCMAKE_C_COMPILER=clang-cl", "-DCMAKE_CXX_COMPILER=clang-cl", "-DCMAKE_LINKER=lld-link",
                       "-DVIBE_ENGINE_SIM_DIR=none")      # (the engine simulator's headers are not standard C++: recorded loops in this build)
    } else {
        $cmakeArgs += @("-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl")
    }
    if ($wantPch) { $cmakeArgs += "-DVIBE_PCH=$wantPch" }
    # cmake's git-clone progress goes to stderr, which $ErrorActionPreference
    # = Stop treats as fatal even when cmake exits 0. Drop to Continue for
    # the native call, then restore.
    $prev = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & cmake @cmakeArgs
    $ErrorActionPreference = $prev
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
}

Write-Host "Building ($kind, in $dir)" -ForegroundColor Cyan
$buildArgs = @("--build", $build)
if ($Target -contains "vibe" -and $Target -notcontains "vibe_city") { $Target += "vibe_city" }      # (the game and its city's code: engine/level_code.h)
if ($Target) { $buildArgs += "--target"; $buildArgs += $Target }
# Several folders, in several trees, may be built at once. They share ONE pool of compile slots, one per thread of the
# machine: a named semaphore every build.ps1 opens and hands to Ninja (its "jobserver" client, Ninja 1.13). A build alone
# gets all of them, two side by side share them, and the machine never runs more compilers than it has threads.
# (Until 2026-12-27 this was `ninja -l <threads>`: Ninja's load figure sinks slowly, so a build that had filled the
#  machine itself then went on with ONE compile at a time for up to a minute.)
# The compilers run below normal priority: a game that is being played, or tested, goes first.
$pool = $null
$oldMakeFlags = $env:MAKEFLAGS
$jobs = 0
# VIBE_BUILD_JOBS=<n> in the environment: at most n compiles at once (outside the pool: Ninja takes one or the other).
if ($env:VIBE_BUILD_JOBS -match '^[1-9]\d*$') { $jobs = [int]$env:VIBE_BUILD_JOBS }
elseif (-not $env:CMAKE_BUILD_PARALLEL_LEVEL) {
    # A compiler takes up to ~0.6 GB: with little memory free, fewer of them.
    $freeGb = 99
    try { $freeGb = (Get-CimInstance Win32_OperatingSystem -ErrorAction Stop).FreePhysicalMemory / 1MB } catch { }
    if ($freeGb -lt 7) {
        $jobs = [Math]::Max(2, [int][Math]::Floor($freeGb / 0.7))
        Write-Host ("Only {0:0.0} GB of memory free: {1} compiles at once" -f $freeGb, $jobs) -ForegroundColor Yellow
    } else {
        try {
            $slots = [Environment]::ProcessorCount
            # (Ninja always has one slot of its own besides the pool's)
            $pool = New-Object System.Threading.Semaphore(($slots - 1), ($slots - 1), "vibe_build_slots")
            $env:MAKEFLAGS = "--jobserver-auth=vibe_build_slots"
        } catch { $pool = $null }
    }
}
if ($jobs -gt 0) { $buildArgs += @("--", "-j", "$jobs") } else { $buildArgs += "--" }
try { (Get-Process -Id $PID).PriorityClass = "BelowNormal" } catch { }      # (what this script starts inherits it)
$prev = $ErrorActionPreference
$ErrorActionPreference = "Continue"
& cmake @buildArgs
$env:MAKEFLAGS = $oldMakeFlags
if ($pool) { $pool.Dispose() }
try { (Get-Process -Id $PID).PriorityClass = "Normal" } catch { }
$ErrorActionPreference = $prev
if ($LASTEXITCODE -ne 0) { throw "build failed" }

if ($Test) {
    Write-Host "Running tests" -ForegroundColor Cyan
    ctest --test-dir $build --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "tests failed" }
}

} finally {
    if ($lockDir) { Remove-Item "${lockDir}_who", $lockDir -Force -ErrorAction SilentlyContinue }
}
