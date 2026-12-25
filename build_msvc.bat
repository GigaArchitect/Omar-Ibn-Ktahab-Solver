@echo off
rem Build Omar Book Cipher on Windows with Visual Studio (MSVC).
rem Run this from an "x64 Native Tools Command Prompt for VS 2019/2022"
rem (or any prompt where cl.exe, link.exe and rc.exe are on PATH).
rem Output: build\msvc\OmarBookCipher.exe
setlocal
cd /d "%~dp0"

where cl >nul 2>nul
if errorlevel 1 (
  echo ERROR: cl.exe was not found on PATH.
  echo Open the "x64 Native Tools Command Prompt for VS" and run this script again.
  exit /b 1
)
where rc >nul 2>nul
if errorlevel 1 (
  echo ERROR: rc.exe was not found on PATH.
  exit /b 1
)

if not exist build\msvc mkdir build\msvc

echo [1/4] Compiling SQLite...
cl /nologo /O2 /MT /TC /D_CRT_SECURE_NO_WARNINGS /c third_party\sqlite3.c /Fo:build\msvc\sqlite3.obj
if errorlevel 1 exit /b 1

echo [2/4] Compiling resources ^(manifest + icon^)...
pushd src
rc /nologo /fo ..\build\msvc\resource.res resource.rc
if errorlevel 1 (
  popd
  exit /b 1
)
popd

echo [3/4] Compiling application...
cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE /Isrc /Ithird_party ^
  /Fo:build\msvc\ /c src\core.cpp src\database.cpp src\platform.cpp src\ui_common.cpp ^
  src\ui_decode.cpp src\ui_editor.cpp src\ui_key.cpp src\main.cpp
if errorlevel 1 exit /b 1

echo [4/4] Linking...
link /nologo /OUT:build\msvc\OmarBookCipher.exe /SUBSYSTEM:WINDOWS ^
  build\msvc\main.obj build\msvc\core.obj build\msvc\database.obj build\msvc\platform.obj ^
  build\msvc\ui_common.obj build\msvc\ui_decode.obj build\msvc\ui_editor.obj build\msvc\ui_key.obj ^
  build\msvc\sqlite3.obj build\msvc\resource.res ^
  comctl32.lib comdlg32.lib shell32.lib gdi32.lib user32.lib advapi32.lib ole32.lib uuid.lib
if errorlevel 1 exit /b 1
echo Built build\msvc\OmarBookCipher.exe

echo Building and running core tests...
cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /Isrc /Ithird_party /Fo:build\msvc\ /c tests\test_main.cpp
if errorlevel 1 exit /b 1
link /nologo /OUT:build\msvc\omarbook_tests.exe build\msvc\test_main.obj build\msvc\core.obj build\msvc\database.obj build\msvc\sqlite3.obj
if errorlevel 1 exit /b 1
build\msvc\omarbook_tests.exe
if errorlevel 1 exit /b 1

echo Done.
endlocal
