# Bakes levels/city/world/range.vgeo (Range.cs). -Preview <png>: also a picture of it, lit from above.
param([string]$Preview = '')
$ErrorActionPreference = 'Stop'
$options = New-Object System.CodeDom.Compiler.CompilerParameters
$options.CompilerOptions = '/optimize'
$options.GenerateInMemory = $true
foreach ($dll in 'System.dll', 'System.Core.dll', 'System.Drawing.dll') { [void]$options.ReferencedAssemblies.Add($dll) }
Add-Type -TypeDefinition (Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'Range.cs')) -CompilerParameters $options
[Range]::Bake((Resolve-Path (Join-Path $PSScriptRoot '../../levels/city/world')).Path, $Preview)
