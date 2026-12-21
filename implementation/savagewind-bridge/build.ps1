# Builds the bridge's library for Savage Wind (build/botwcraft_savagewind.dll). g++ (MinGW-w64, GCC 13 or newer): on the PATH, or -Gxx.
param([string]$Gxx='g++')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path build,lab | Out-Null
    & $Gxx -std=c++23 -O2 -Wall -Wextra -Wno-missing-field-initializers -shared -static probe.cpp -o build/botwcraft_savagewind.dll
    if($LASTEXITCODE -ne 0){throw 'The build failed'}
    Get-FileHash build/botwcraft_savagewind.dll -Algorithm SHA256
} finally {Pop-Location}
