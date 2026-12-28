# Builds tools/dev/shader_regs.cpp (what the driver makes of a shader) into build\shader_regs\shader_regs.exe:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools\dev\shader_regs.ps1
Set-Location (Join-Path $PSScriptRoot '..\..')
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$sdk = $env:VULKAN_SDK
$out = 'build\shader_regs'
New-Item -ItemType Directory -Force $out | Out-Null
cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && cl /nologo /std:c++20 /O2 /EHsc /MD /I `"$sdk\Include`" /I `"$sdk\Source\SPIRV-Reflect`" tools\dev\shader_regs.cpp `"$sdk\Source\SPIRV-Reflect\spirv_reflect.c`" /Fo$out\ /Fe$out\shader_regs.exe `"$sdk\Lib\vulkan-1.lib`""
