#!/bin/sh
# The bridge's library with MinGW-w64: the shaders first, as a header (build.ps1 does the same from PowerShell).
cd "$(dirname "$0")" && mkdir -p build || exit 1
GLSLANG=${GLSLANG:-/c/msys64/mingw64/bin/glslangValidator}
{ echo "// Made by build.sh from shaders/."; echo "#pragma once"; echo "namespace spv {"; } > build/shaders.h
for s in shaders/*; do n=$(basename "$s" | tr . _); $GLSLANG -V --target-env vulkan1.3 --quiet --vn "$n" -o build/$n.h "$s" || exit 1; grep -v "#pragma once" build/$n.h >> build/shaders.h; done
echo "}" >> build/shaders.h
${CXX:-/c/mingw64/bin/g++.exe} -std=c++23 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-misleading-indentation -I../botw-live-bridge/vendor/Vulkan-Headers/include -shared -static probe.cpp -o build/botwcraft_savagewind.dll /c/Windows/System32/vulkan-1.dll
