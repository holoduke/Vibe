# Three independently extractable ZIPs. Balance by bytes, keep paths under Vibe/.
param([Parameter(Mandatory)][string]$Directory, [Parameter(Mandatory)][string]$Version)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$directory=(Resolve-Path -LiteralPath $Directory).Path
$files=@(Get-ChildItem -LiteralPath "$directory/Vibe" -File -Recurse -Force |
    Where-Object { $_.FullName.Substring($directory.Length+1) -notmatch '^Vibe\\(cache\\|vibe.*\.(cache|stamp|log|ini|txt|cfg)$)' } |
    Sort-Object @{Expression='Length';Descending=$true},FullName)
if ($files.Count -lt 3) { throw 'Incomplete staging folder' }
$parts=1..3 | ForEach-Object {
    [PSCustomObject]@{Bytes=0L; Files=[Collections.ArrayList]::new(); Path="$directory/Vibe-$Version-win64-$_.zip"}
}
foreach($file in $files) {
    $part=$parts[0]
    foreach ($candidate in $parts) { if($candidate.Bytes -lt $part.Bytes){ $part=$candidate } }
    $part.Bytes += $file.Length
    [void]$part.Files.Add($file)
}
foreach($part in $parts) {
    $zip=[IO.Compression.ZipFile]::Open($part.Path,'Create')
    try {
        foreach($file in $part.Files) {
            $name=$file.FullName.Substring($directory.Length+1).Replace('\','/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,$file.FullName,$name,'Fastest')
        }
    } finally { $zip.Dispose() }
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
