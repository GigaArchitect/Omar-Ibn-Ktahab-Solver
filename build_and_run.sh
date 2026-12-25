#!/bin/bash
set -e
cd "$(dirname "$0")"

echo "=== Omar Book Cipher: Build and Run ==="
mkdir -p build/win

echo "[1/4] Compiling SQLite for Windows..."
zig cc -target x86_64-windows-gnu -O2 -std=c11 -c third_party/sqlite3.c -o build/win/sqlite3.o

echo "[2/4] Compiling resources..."
zig rc /fo build/win/resource.res src/resource.rc

echo "[3/4] Compiling application sources..."
for f in core database platform ui_common ui_decode ui_editor ui_key main; do
  echo "  Compiling $f..."
  zig c++ -target x86_64-windows-gnu -O2 -Wall -Wextra -Isrc -Ithird_party -c "src/$f.cpp" -o "build/win/$f.o"
done

echo "[4/4] Linking..."
zig c++ -target x86_64-windows-gnu -O2 -Wl,--subsystem,windows \
  -o build/win/OmarBookCipher.exe build/win/*.o build/win/resource.res \
  -lcomctl32 -lcomdlg32 -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid

echo "=== Binary built: build/win/OmarBookCipher.exe ==="

export WINEPREFIX=/home/cyberman/.wine-omartest
export WINELOADER=/tmp/wine-root/usr/lib/wine/wine64
export WINESERVER=/tmp/wine-root/usr/lib/wine/wineserver64
export WINEDLLPATH=/tmp/wine-root/usr/lib/x86_64-linux-gnu/wine
export WINEDEBUG=-all
export DISPLAY=:0

echo "Launching under Wine..."
timeout 300 "$WINELOADER" build/win/OmarBookCipher.exe --db /tmp/omartest/gui.db \
  >/tmp/omarbook_wine.log 2>&1 </dev/null &

sleep 8
echo "=== Verification ==="
xwininfo -root -all 2>/dev/null | grep -i "OmarBook" | head -3 || true
echo "=== Done ==="
