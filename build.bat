@echo off
rem Build Omar Book Cipher on Windows with MinGW-w64 (g++, gcc, windres).
rem Install MSYS2 MinGW-w64 or w64devkit and make sure g++, gcc and windres
rem are on PATH. Output: build\win\OmarBookCipher.exe
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if errorlevel 1 (
  echo ERROR: g++ was not found on PATH.
  echo Install MinGW-w64 ^(for example MSYS2 mingw-w64-x86_64-gcc or w64devkit^).
  exit /b 1
)
where gcc >nul 2>nul
if errorlevel 1 (
  echo ERROR: gcc was not found on PATH.
  exit /b 1
)
where windres >nul 2>nul
if errorlevel 1 (
  echo ERROR: windres was not found on PATH.
  exit /b 1
)

if not exist build\win mkdir build\win

echo [1/4] Compiling SQLite...
gcc -O2 -std=c11 -c third_party\sqlite3.c -o build\win\sqlite3.o
if errorlevel 1 exit /b 1

echo [2/4] Compiling resources ^(manifest + icon^)...
pushd src
windres -O coff -o ..\build\win\resource.res resource.rc
if errorlevel 1 (
  popd
  exit /b 1
)
popd

echo [3/4] Compiling application...
for %%f in (core database platform ui_common ui_decode ui_editor ui_key main) do (
  g++ -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -Isrc -Ithird_party -c src\%%f.cpp -o build\win\%%f.o
  if errorlevel 1 exit /b 1
)

echo [4/4] Linking...
g++ -O2 -mwindows -static -o build\win\OmarBookCipher.exe ^
  build\win\main.o build\win\core.o build\win\database.o build\win\platform.o ^
  build\win\ui_common.o build\win\ui_decode.o build\win\ui_editor.o build\win\ui_key.o ^
  build\win\sqlite3.o build\win\resource.res ^
  -lcomctl32 -lcomdlg32 -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid
if errorlevel 1 exit /b 1
echo Built build\win\OmarBookCipher.exe

echo Building and running core tests...
g++ -std=c++17 -O2 -Wall -Wextra -Isrc -Ithird_party tests\test_main.cpp src\core.cpp src\database.cpp build\win\sqlite3.o -static -o build\win\omarbook_tests.exe
if errorlevel 1 exit /b 1
build\win\omarbook_tests.exe
if errorlevel 1 exit /b 1

echo Done.
endlocal
