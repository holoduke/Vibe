# Package the opt-in [.impactmap] output for offline comparison.
# The template also accepts log files directly in the browser.
param(
    [Parameter(Mandatory=$true)][string]$Current,
    [string]$Baseline,
    [string]$Output = "build/trshot/impact.html"
)
$ErrorActionPreference = 'Stop'
function Get-ImpactPayload([string]$Path) {
    if (!$Path) { return '' }
    $records = @(Get-Content -LiteralPath $Path | Where-Object { $_.StartsWith('[impact] ') })
    if ($records.Count -eq 0) { throw "No impact records in $Path" }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($records -join "`n"))
    return [Convert]::ToBase64String($bytes)
}
$template = Join-Path $PSScriptRoot 'impact_map.html'
$page = [IO.File]::ReadAllText($template)
$page = $page.Replace('<!--current-data-->',(Get-ImpactPayload $Current))
$page = $page.Replace('<!--baseline-data-->',(Get-ImpactPayload $Baseline))
$dest = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
[IO.File]::WriteAllText($dest,$page,[Text.UTF8Encoding]::new($false))
Write-Output $dest
