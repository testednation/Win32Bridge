#!/usr/bin/env bash
set -euo pipefail

VER="${1:-v1.0.0}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/5] Linux host unit tests ==="
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure

echo "=== [2/5] MinGW-w64 Win64 (x86_64) Release build ==="
cmake -S . -B build-win64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release -DW32B_BUILD_TESTS=OFF
cmake --build build-win64

echo "=== [3/5] MinGW-w64 Win32 (i686) Release build ==="
cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-i686.cmake -DCMAKE_BUILD_TYPE=Release -DW32B_BUILD_TESTS=OFF
cmake --build build-win32

echo "=== [4/5] PE Import Audit (Zero third-party DLLs) ==="
audit_pe() {
    local bin="$1"
    local tool="$2"
    echo "--- Auditing $bin ---"
    local dlls
    dlls="$("$tool" -p "$bin" | grep "DLL Name:" | awk '{print $3}' | sort -u)"
    echo "$dlls"
    if echo "$dlls" | grep -iE '(libgcc|libstdc\+\+|libwinpthread|msvcrt[0-9]|vcruntime|ucrtbase)' >/dev/null; then
        echo "ERROR: Forbidden non-stock runtime DLL found in $bin!"
        exit 1
    fi
}

audit_pe build-win64/msdispatch.exe x86_64-w64-mingw32-objdump
audit_pe build-win64/Win32Bridge.exe x86_64-w64-mingw32-objdump
audit_pe build-win32/msdispatch.exe i686-w64-mingw32-objdump
audit_pe build-win32/Win32Bridge.exe i686-w64-mingw32-objdump

echo "=== [5/5] Stripping & packaging portable archives + SHA256SUMS.txt ==="
rm -rf dist
mkdir -p dist/stage-win64 dist/stage-win32

cp build-win64/msdispatch.exe build-win64/Win32Bridge.exe README.md LICENSE dist/stage-win64/
cp build-win32/msdispatch.exe build-win32/Win32Bridge.exe README.md LICENSE dist/stage-win32/

x86_64-w64-mingw32-strip --strip-unneeded dist/stage-win64/*.exe
i686-w64-mingw32-strip --strip-unneeded dist/stage-win32/*.exe

ls -lh dist/stage-win64/*.exe dist/stage-win32/*.exe

(cd dist/stage-win64 && zip -9 -r -q "../Win32Bridge-${VER}-win64-portable.zip" .)
(cd dist/stage-win32 && zip -9 -r -q "../Win32Bridge-${VER}-win32-portable.zip" .)
rm -rf dist/stage-win64 dist/stage-win32

(cd dist && sha256sum *.zip > SHA256SUMS.txt)
ls -lh dist/
cat dist/SHA256SUMS.txt
