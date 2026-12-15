# Run monthly. Default is inventory only. -Apply removes old disposable
# output and clean merged agent checkouts. Never touch build or build_ship.
[CmdletBinding(SupportsShouldProcess)]
param([switch]$Apply, [ValidateRange(7,3650)][int]$Days=30)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../..").Path
$cutoff=(Get-Date).AddDays(-$Days)
$agents=Join-Path $root '.claude/worktrees'
$cache=Join-Path $env:LOCALAPPDATA 'vibe_build_cache/shaders'
function Test-PlainFolder([string]$path) {
    $dir=Get-Item -LiteralPath $path -Force
    return ($dir.PSIsContainer -and !($dir.Attributes -band [IO.FileAttributes]::ReparsePoint))
}
if ($Apply -and ((Get-Process vibe,ninja,glslc -ErrorAction SilentlyContinue) -or
    (Get-ChildItem "$root/build/trshot" -Force -Filter '.*lock*'))) { throw 'Build or game active. Try later.' }
foreach ($dir in Get-ChildItem $root -Directory -Filter 'build_*') {
    if ($dir.Name -notmatch '^build_[a-z0-9_]+$' -or $dir.Name -in 'build_ship','build_debug' -or
        $dir.LastWriteTime -ge $cutoff -or !(Test-PlainFolder $dir.FullName)) { continue }
    $path=$dir.FullName
    if (!(Test-Path -LiteralPath "$path/CMakeCache.txt") -or !(Test-Path -LiteralPath "$path/.ninja_log")) { continue }
    if ((Get-Item "$path/.ninja_log").LastWriteTime -ge $cutoff) { continue }
    if (git -C $root ls-files -- $dir.Name) { continue }
    if ($LASTEXITCODE) { throw 'Cannot check tracked files' }
    # Walk without descending into junctions or symbolic links.
    $pending=[Collections.Generic.Stack[string]]::new()
    $pending.Push($path)
    $keep=$false
    while ($pending.Count -and !$keep) {
        foreach ($item in Get-ChildItem -LiteralPath $pending.Pop() -Force) {
            if ($item.LastWriteTime -ge $cutoff -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { $keep=$true; break }
            if ($item.PSIsContainer) { $pending.Push($item.FullName) }
        }
    }
    if ($keep) { continue }
    Write-Output "Old build $path"
    if ($Apply -and $PSCmdlet.ShouldProcess($path,'Remove old build')) { Remove-Item -LiteralPath $path -Force -Recurse }
}
if ((Test-Path $agents) -and (Test-PlainFolder $agents) -and (Test-PlainFolder "$root/.claude")) {
    $list=(git -C $root worktree list --porcelain) -join "`n"
    foreach ($entry in $list.Split(@("`n`n"),[StringSplitOptions]::RemoveEmptyEntries)) {
        if ($entry -match '(?m)^locked|^prunable' -or $entry -notmatch '(?m)^worktree (.+)$') { continue }
        $path=[IO.Path]::GetFullPath($Matches[1])
        if ((Split-Path $path) -ne [IO.Path]::GetFullPath($agents) -or (Split-Path $path -Leaf) -notmatch '^agent-[a-f0-9]+$') { continue }
        if (!(Test-Path $path) -or !(Test-PlainFolder $path) -or (Get-Item $path).LastWriteTime -ge $cutoff) { continue }
        $index=git -C $path rev-parse --path-format=absolute --git-path index
        if ($LASTEXITCODE -or (Get-Item $index).LastWriteTime -ge $cutoff) { continue }
        git -C $root merge-base --is-ancestor (git -C $path rev-parse HEAD) HEAD
        if ($LASTEXITCODE) { continue }
        $changes=git --no-optional-locks -C $path status --porcelain --ignored --untracked-files=normal
        if ($changes -or $LASTEXITCODE) { continue }
        Write-Output "Merged and clean $path"
        if ($Apply -and $PSCmdlet.ShouldProcess($path,'Remove merged checkout')) {
            git -C $root worktree remove -- $path
            if ($LASTEXITCODE) { throw "Git refused removal of $path" }
        }
    }
}
if ((Test-Path $cache) -and (Test-PlainFolder $cache)) {
    $old=@(Get-ChildItem -LiteralPath $cache -File -Recurse | Where-Object {
        $_.Extension -in '.spv','.tmp' -and $_.LastWriteTime -lt $cutoff -and
        !$_.LinkType -and $_.FullName.StartsWith([IO.Path]::GetFullPath($cache)+'\')
    })
    Write-Output "Old shader files $($old.Count)"
    if ($Apply -and $PSCmdlet.ShouldProcess($cache,'Remove cold shaders')) {
        foreach ($file in $old) { Remove-Item -LiteralPath $file.FullName }
    }
}
