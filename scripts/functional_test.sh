#!/usr/bin/env bash
set -euo pipefail

VER="${1:-v2.5.0}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

export WINEPREFIX="$HOME/.wine-w32b"
export WINEDEBUG=-all
WINE="/usr/lib/wine/wine64"

if [ ! -x "$WINE" ]; then
    echo "SKIP: wine64 not found at $WINE"
    exit 0
fi

TMP_STAGE="$HOME/.w32b-functest"
rm -rf "$TMP_STAGE"
mkdir -p "$TMP_STAGE"
unzip -q -o "dist/Win32Bridge-${VER}-win64-portable.zip" -d "$TMP_STAGE"

GUI_EXE="$TMP_STAGE/Win32Bridge-${VER}-x64.exe"
DISP_EXE="$TMP_STAGE/msdispatch-${VER}-x64.exe"

echo "=== [1/4] Testing Versioned Executables Exist ==="
test -f "$GUI_EXE"
test -f "$DISP_EXE"
echo "[PASS] Found $(basename "$GUI_EXE") and $(basename "$DISP_EXE")"

echo "=== [2/4] Running Win32Bridge --self-test under Wine64 ==="
"$WINE" "$GUI_EXE" --self-test
echo "[PASS] Win32Bridge --self-test exited 0"

echo "=== [3/4] Running msdispatch CLI & Routing Functional Tests under Wine64 ==="
"$WINE" "$DISP_EXE" --noop
echo "[PASS] msdispatch --noop exited 0"

REG_OUT="$TMP_STAGE/exported.reg"
"$WINE" "$DISP_EXE" --export-reg "Z:$(echo "$REG_OUT" | sed 's|/|\\|g')"
test -s "$REG_OUT"
grep -q "msdispatch-${VER}-x64.exe" "$REG_OUT"
grep -q "ms-settings" "$REG_OUT"
echo "[PASS] msdispatch --export-reg generated valid .reg referencing versioned msdispatch-${VER}-x64.exe"

echo "=== [4/4] Live GUI Window-Creation Functional Tests (Xvfb + Wine64) ==="
smoke_gui() {
    local label="$1"
    local args="$2"
    local pat="$3"
    xvfb-run -a -s "-screen 0 1280x840x24" bash -c "
        \"$WINE\" \"$GUI_EXE\" $args &
        WPID=\$!
        WID=\"\"
        for i in \$(seq 1 35); do
            WID=\$(xdotool search --name \"$pat\" 2>/dev/null | head -n 1 || true)
            if [ -n \"\$WID\" ]; then break; fi
            sleep 0.25
        done
        kill \$WPID 2>/dev/null || true
        /usr/lib/wine/wineserver -k 2>/dev/null || true
        if [ -z \"\$WID\" ]; then
            echo \"[FAIL] GUI window did not appear for: $label (expected title matching '$pat')\"
            exit 1
        fi
        echo \"[PASS] GUI window mapped cleanly: $label (WID=\$WID)\"
    "
}

smoke_gui "Hub (Colorful Simple Mode)"      "--simple"            "Win32Bridge v2.5.0"
smoke_gui "Hub (Advanced Mode)"             "--advanced"          "Win32Bridge v2.5.0"
smoke_gui "Wi-Fi & Network Manager"         "--applet wifi"       "Wi-Fi"
smoke_gui "Win11 Annoyances & Fixes"        "--applet fixes"      "Win11 Fixes"
smoke_gui "Disk & Network I/O Tweaks"       "--applet io"         "Win11 Fixes"
smoke_gui "Multi-Shell Companion Bridge"    "--applet shells"     "Multi-Shell"
smoke_gui "Classic Explorer Tweaks"         "--applet tweaks"     "Multi-Shell"
smoke_gui "UWP Component Manager"           "--applet uwp"        "UWP"
smoke_gui "Clipboard History"               "--applet clipboard"  "Clipboard"
smoke_gui "Virtual Desktops & Switcher"     "--applet desktops"   "Virtual Desktops"
smoke_gui "Sound & VU Mixer"                "--applet sound"      "Sound"
smoke_gui "Display, HDR & DPI"              "--applet display"    "Display"
smoke_gui "Default Apps Manager"            "--applet defaultapps" "Default Apps"
smoke_gui "Sound Recorder (WAV)"            "--applet recorder"   "Sound Recorder"

rm -rf "$TMP_STAGE"
echo "=== ALL WIN32BRIDGE ${VER} FUNCTIONAL TESTS PASSED! ==="
