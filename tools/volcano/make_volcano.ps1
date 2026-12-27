$ErrorActionPreference = 'Stop'
$options = New-Object System.CodeDom.Compiler.CompilerParameters
$options.CompilerOptions = '/optimize'
$options.GenerateInMemory = $true
[void]$options.ReferencedAssemblies.Add('System.dll')
[void]$options.ReferencedAssemblies.Add('System.Core.dll')
Add-Type -TypeDefinition (Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'Bruna.cs')) -CompilerParameters $options
[Bruna]::Bake((Resolve-Path (Join-Path $PSScriptRoot '../../levels/city/world')).Path)
