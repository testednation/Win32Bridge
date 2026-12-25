#!/usr/bin/env bash
set -euo pipefail

VER="${1:-v2.5.0}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/6] Linux host unit tests ==="
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
ctest --test-dir build-linux --output-on-failure

echo "=== [2/6] MinGW-w64 Win64 (x86_64) Release build ==="
cmake -S . -B build-win64 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release -DW32B_BUILD_TESTS=OFF
cmake --build build-win64

echo "=== [3/6] MinGW-w64 Win32 (i686) Release build ==="
cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-i686.cmake -DCMAKE_BUILD_TYPE=Release -DW32B_BUILD_TESTS=OFF
cmake --build build-win32

echo "=== [4/6] MinGW-w64 Win32 XP SP3 (i686, subsystem 5.01) Release build ==="
cmake -S . -B build-win32-xp -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-i686.cmake -DCMAKE_BUILD_TYPE=Release -DW32B_BUILD_TESTS=OFF -DW32B_WINXP_TARGET=ON
cmake --build build-win32-xp

echo "=== [5/6] PE Import & Subsystem Audit (Zero third-party DLLs + WinXP SP3 check) ==="
audit_pe() {
    local bin="$1"
    local tool="$2"
    local xp_check="${3:-0}"
    echo "--- Auditing $bin ---"
    local dump
    dump="$("$tool" -p "$bin")"
    local dlls
    dlls="$(echo "$dump" | grep "DLL Name:" | awk '{print $3}' | sort -u)"
    echo "$dlls"
    if echo "$dlls" | grep -iE '(libgcc|libstdc\+\+|libwinpthread|msvcrt[0-9]|vcruntime|ucrtbase)' >/dev/null; then
        echo "ERROR: Forbidden non-stock runtime DLL found in $bin!"
        exit 1
    fi
    if [ "$xp_check" = "1" ]; then
        if ! grep -q "MajorSubsystemVersion[[:space:]]*5$" <<< "$dump" || ! grep -q "MinorSubsystemVersion[[:space:]]*1$" <<< "$dump"; then
            echo "ERROR: Expected Subsystem 5.01 (Windows XP SP3) in $bin!"
            exit 1
        fi
        # Verify zero Vista+ static API imports
        if grep -E '\b(GetTickCount64|RegDeleteTreeW|InetNtop|QueryFullProcessImageName|AddClipboardFormatListener|InitOnceExecuteOnce|QueryDisplayConfig|SleepConditionVariableCS|InitializeConditionVariable|WakeConditionVariable|WakeAllConditionVariable|AcquireSRWLock)\b' <<< "$dump" >/dev/null; then
            echo "ERROR: Vista+ static API import detected in WinXP SP3 binary $bin!"
            grep -E '\b(GetTickCount64|RegDeleteTreeW|InetNtop|QueryFullProcessImageName|AddClipboardFormatListener|InitOnceExecuteOnce|QueryDisplayConfig|SleepConditionVariableCS|InitializeConditionVariable|WakeConditionVariable|WakeAllConditionVariable|AcquireSRWLock)\b' <<< "$dump"
            exit 1
        fi
        echo "[PASS] WinXP SP3 Subsystem 5.01 & zero Vista+ static imports verified."
    fi
}

audit_pe build-win64/msdispatch.exe x86_64-w64-mingw32-objdump 0
audit_pe build-win64/Win32Bridge.exe x86_64-w64-mingw32-objdump 0
audit_pe build-win32/msdispatch.exe i686-w64-mingw32-objdump 0
audit_pe build-win32/Win32Bridge.exe i686-w64-mingw32-objdump 0
audit_pe build-win32-xp/msdispatch.exe i686-w64-mingw32-objdump 1
audit_pe build-win32-xp/Win32Bridge.exe i686-w64-mingw32-objdump 1

echo "=== [6/6] Stripping & packaging versioned binaries + portable archives + SHA256SUMS.txt ==="
rm -rf dist
mkdir -p dist/stage-win64 dist/stage-win32 dist/stage-win32-xp

# Versioned filenames inside portable zips (supported natively via find_sibling_exe!)
cp build-win64/Win32Bridge.exe    "dist/stage-win64/Win32Bridge-${VER}-x64.exe"
cp build-win64/msdispatch.exe     "dist/stage-win64/msdispatch-${VER}-x64.exe"
cp README.md LICENSE dist/stage-win64/

cp build-win32/Win32Bridge.exe    "dist/stage-win32/Win32Bridge-${VER}-x86.exe"
cp build-win32/msdispatch.exe     "dist/stage-win32/msdispatch-${VER}-x86.exe"
cp README.md LICENSE dist/stage-win32/

cp build-win32-xp/Win32Bridge.exe "dist/stage-win32-xp/Win32Bridge-${VER}-win32-xp.exe"
cp build-win32-xp/msdispatch.exe  "dist/stage-win32-xp/msdispatch-${VER}-win32-xp.exe"
cp README.md LICENSE dist/stage-win32-xp/

x86_64-w64-mingw32-strip --strip-unneeded dist/stage-win64/*.exe
i686-w64-mingw32-strip --strip-unneeded dist/stage-win32/*.exe
i686-w64-mingw32-strip --strip-unneeded dist/stage-win32-xp/*.exe

ls -lh dist/stage-win64/*.exe dist/stage-win32/*.exe dist/stage-win32-xp/*.exe

(cd dist/stage-win64    && zip -9 -r -q "../Win32Bridge-${VER}-win64-portable.zip" .)
(cd dist/stage-win32    && zip -9 -r -q "../Win32Bridge-${VER}-win32-portable.zip" .)
(cd dist/stage-win32-xp && zip -9 -r -q "../Win32Bridge-${VER}-win32-xp-portable.zip" .)
rm -rf dist/stage-win64 dist/stage-win32 dist/stage-win32-xp

(cd dist && sha256sum *.zip > SHA256SUMS.txt)
ls -lh dist/
cat dist/SHA256SUMS.txt
