# Downloads the NVIDIA Streamline SDK (DLSS) into external/streamline.
# Usage (from the project root):  powershell -File scripts/fetch_streamline.ps1
$ErrorActionPreference = "Stop"
$ver = "v2.14.16"
$sha256 = "32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b"
$url = "https://github.com/NVIDIA-RTX/Streamline/releases/download/$ver/streamline-sdk-$ver.zip"
$root = Split-Path -Parent $PSScriptRoot
$dl = Join-Path $root "external/_dl"
$dst = Join-Path $root "external/streamline"
New-Item -ItemType Directory -Force $dl | Out-Null
$zip = Join-Path $dl "streamline-sdk-$ver.zip"
$legacy = Join-Path $dl "streamline.zip"
function Test-StreamlinePackage([string]$Path) {
    return (Test-Path -LiteralPath $Path -PathType Leaf) -and
           ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $sha256)
}
if (-not (Test-StreamlinePackage $zip)) {
    if (Test-StreamlinePackage $legacy) {
        $zip = $legacy
    } else {
        Write-Host "Downloading Streamline $ver ..."
        Invoke-WebRequest $url -OutFile $zip
        if (-not (Test-StreamlinePackage $zip)) { throw "Streamline $ver download failed verification" }
    }
}
if (Test-Path -LiteralPath $dst) {
    $target = Get-Item -LiteralPath $dst
    if ($target.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "The Streamline SDK is shared. Run this script in the checkout that owns $dst."
    }
    Remove-Item -LiteralPath $dst -Recurse -Force
}
Expand-Archive $zip -DestinationPath $dst
Write-Host "Streamline extracted to $dst - re-run build.ps1 to enable DLSS (fsr2_enabled = 1, fsr_backend = 2)."
