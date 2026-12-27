# Fail before mirroring anything. Check actual files, including untracked
# textures and ignored generated assets which robocopy will also send.
param([string[]]$Root = @("$PSScriptRoot/../../assets", "$PSScriptRoot/../../levels"))
$ErrorActionPreference = 'Stop'
$count = 0
foreach ($folder in $Root) {
$rootPath = (Resolve-Path -LiteralPath $folder).Path
foreach ($path in [IO.Directory]::EnumerateFiles($rootPath,'*',[IO.SearchOption]::AllDirectories)) {
    $info = [IO.FileInfo]::new($path)
    if ($info.Length -gt 1024 -or $info.Length -lt 30) { continue }
    $bytes = [IO.File]::ReadAllBytes($path)
    if ([Text.Encoding]::ASCII.GetString($bytes) -match '^version https://(git-lfs.github.com/spec|hawser.github.com/spec)/v1\s') {
        [Console]::Error.WriteLine("Git LFS pointer in $path")
        ++$count
    }
}
Write-Output "Asset check: $rootPath"
}
if ($count) { throw "$count unresolved assets. Run git lfs pull before syncing." }
Write-Output "Asset check passed"
