# Three independently extractable ZIPs. Keep the motion model optional, keep paths under Vibe/.
param([Parameter(Mandatory)][string]$Directory, [Parameter(Mandatory)][string]$Version)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$directory=(Resolve-Path -LiteralPath $Directory).Path
$files=@(Get-ChildItem -LiteralPath "$directory/Vibe" -File -Recurse -Force |
    Where-Object { $_.FullName.Substring($directory.Length+1) -notmatch '^Vibe\\(cache\\|vibe.*\.(cache|stamp|log|ini|txt|cfg)$)' } |
    Sort-Object @{Expression='Length';Descending=$true},FullName)
if ($files.Count -lt 3) { throw 'Incomplete staging folder' }
$parts=foreach ($name in 'windows-x64','people','motionbricks') {
    [PSCustomObject]@{Files=[Collections.ArrayList]::new(); Path="$directory/Vibe-$Version-$name.zip"}
}
foreach($file in $files) {
    $relative=$file.FullName.Substring($directory.Length+1)
    $index = if ($relative.StartsWith('Vibe\assets\people_mh\')) {1}
             elseif ($relative.StartsWith('Vibe\assets\mbricks\')) {2}
             else {0}
    [void]$parts[$index].Files.Add($file)
}
if ($parts[1].Files.Count -eq 0 -or $parts[2].Files.Count -eq 0) { throw 'Missing character or MotionBricks assets' }
foreach($part in $parts) {
    $zip=[IO.Compression.ZipFile]::Open($part.Path,'Create')
    try {
        foreach($file in $part.Files) {
            $name=$file.FullName.Substring($directory.Length+1).Replace('\','/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$file.FullName,$name,'Optimal')
        }
    } finally { $zip.Dispose() }
    if ((Get-Item -LiteralPath $part.Path).Length -ge 2GB) { throw "Archive too large for GitHub: $($part.Path)" }
    $zip=[IO.Compression.ZipFile]::OpenRead($part.Path)
    try {
        if ($zip.Entries.Count -ne $part.Files.Count) { throw 'Archive entry count mismatch' }
        foreach($entry in $zip.Entries) {
            if ($entry.Length -ne (Get-Item -LiteralPath "$directory/$($entry.FullName)").Length) { throw $entry.FullName }
        }
    } finally { $zip.Dispose() }
    $hash=(Get-FileHash -LiteralPath $part.Path -Algorithm SHA256).Hash
    "$hash  $([IO.Path]::GetFileName($part.Path))" | Add-Content -Encoding ascii "$directory/SHA256SUMS"
}
