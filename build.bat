@echo off
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if not errorlevel 1 goto build_mingw

where cl >nul 2>nul
if not errorlevel 1 goto build_msvc

echo No C++ compiler found.
echo Install MinGW-w64 and add g++ to PATH, or run this from a Visual Studio Developer Command Prompt.
exit /b 1

:build_mingw
if not exist build mkdir build
echo Building with MinGW g++...
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Isrc ^
    src\main.cpp src\game.cpp src\ui.cpp ^
    -static -o build\idle_crypt.exe
if errorlevel 1 exit /b 1
echo Built build\idle_crypt.exe
exit /b 0

:build_msvc
if not exist build mkdir build
echo Building with MSVC...
pushd build
cl /nologo /std:c++17 /O2 /W4 /EHsc /utf-8 /I..\src ^
   ..\src\main.cpp ..\src\game.cpp ..\src\ui.cpp ^
   /Fe:idle_crypt.exe
set BUILD_RESULT=%errorlevel%
popd
if not "%BUILD_RESULT%"=="0" exit /b 1
del /q build\*.obj 2>nul
echo Built build\idle_crypt.exe
exit /b 0
