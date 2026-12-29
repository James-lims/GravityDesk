@echo off
setlocal
set "target=%LOCALAPPDATA%\GravityDesk"
if not exist "%~dp0GravityDesk.exe" goto failed
start "" /wait "%~dp0GravityDesk.exe" --remove
if errorlevel 1 goto failed
if exist "%target%\GravityDesk.exe" del /Q "%target%\GravityDesk.exe"
if exist "%target%\GravityDesk.exe" goto failed
if exist "%target%\" rmdir "%target%" 2>nul
echo GravityDesk removed.
exit /b 0
:failed
echo Please exit gravity mode and retry from the extracted folder.
pause
exit /b 1
