@echo off
rem Doomsday Wiki launcher for Windows. Double-click this file.
setlocal
cd /d "%~dp0"

if exist "%~dp0doomsday-wiki.exe" (
  "%~dp0doomsday-wiki.exe" %*
  goto :end
)

echo.
echo doomsday-wiki.exe was not found in this folder.
echo Put the program, the content folder, the data folder and the web folder
echo in the same folder as this file.
echo.
pause

:end
endlocal
