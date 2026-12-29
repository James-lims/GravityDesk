@echo off
setlocal
if not exist "%~dp0GravityDesk.exe" goto failed
start "" /wait "%~dp0GravityDesk.exe" --stop
if errorlevel 1 goto failed
start "" /wait "%~dp0GravityDesk.exe" --install
if errorlevel 1 goto failed
echo GravityDesk installed. Open GravityDesk from Start or use the desktop menu.
exit /b 0
:failed
echo Could not install GravityDesk. Exit gravity mode and retry from the extracted folder.
pause
exit /b 1

