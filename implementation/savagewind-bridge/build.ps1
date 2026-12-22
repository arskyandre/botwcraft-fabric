# Builds the bridge's library for Savage Wind (build/botwcraft_savagewind.dll): the shaders first, as a header (build.sh does the same).
# g++ (MinGW-w64, GCC 13 or newer) and glslangValidator: on the PATH, or named by -Gxx and -Glslang.
param([string]$Gxx='g++',[string]$Glslang='glslangValidator')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $headers='../botw-live-bridge/vendor/Vulkan-Headers/include'
    if(-not(Test-Path "$headers/vulkan/vulkan.h")){throw 'The Vulkan headers are missing: docs/building.md says how to get them'}
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $lines=@('// Made by build.ps1 from shaders/.','#pragma once','namespace spv {')
    foreach($shader in Get-ChildItem shaders -File){
        $name=$shader.Name.Replace('.','_')
        & $Glslang -V --target-env vulkan1.3 --quiet --vn $name -o "build/$name.h" $shader.FullName
        if($LASTEXITCODE -ne 0){throw "The shader $($shader.Name) was not built"}
        $lines+=Get-Content "build/$name.h" | Where-Object {$_ -notmatch '#pragma once'}
    }
    ($lines+'}') | Set-Content build/shaders.h -Encoding ascii
    & $Gxx -std=c++23 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation "-I$headers" -shared -static probe.cpp -o build/botwcraft_savagewind.dll "$env:SystemRoot/System32/vulkan-1.dll"
    if($LASTEXITCODE -ne 0){throw 'The build failed'}
    Get-FileHash build/botwcraft_savagewind.dll -Algorithm SHA256
} finally {Pop-Location}
