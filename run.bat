@echo off
rem Doomsday Wiki launcher for Windows. Double-click this file.
setlocal enabledelayedexpansion
cd /d "%~dp0"

rem Find the program: here first, then one folder down (common after unzip).
set "EXE="
if exist "%~dp0doomsday-wiki.exe" set "EXE=%~dp0doomsday-wiki.exe"
if not defined EXE (
  for /d %%D in ("%~dp0*") do (
    if not defined EXE if exist "%%~fD\doomsday-wiki.exe" set "EXE=%%~fD\doomsday-wiki.exe"
  )
)

if not defined EXE (
  echo.
  echo doomsday-wiki.exe was not found near this file.
  echo.
  echo Unzip the whole download first. Then keep these in one folder:
  echo   run.bat
  echo   doomsday-wiki.exe
  echo   content folder
  echo   data folder
  echo   web folder
  echo.
  pause
  exit /b 1
)

for %%A in ("!EXE!") do set "BINDIR=%%~dpA"
set "BINDIR=!BINDIR:~0,-1!"

set "MISSING="
for %%P in (content data web) do (
  if not exist "!BINDIR!\%%P" set "MISSING=!MISSING! %%P"
)
if defined MISSING (
  echo.
  echo These folders are missing next to doomsday-wiki.exe:!MISSING!
  echo Put them in the same folder as the program, then run this file again.
  echo.
  pause
  exit /b 1
)

"!EXE!" %*
if errorlevel 1 pause
endlocal
