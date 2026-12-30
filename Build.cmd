@echo off
setlocal
pushd "%~dp0"
if not exist build-local mkdir build-local
if not exist dist mkdir dist
set "flags=-std=c++20 -O2 -static -Wall -Wextra -Wno-missing-field-initializers"
set "libs=-lshell32 -lole32 -luuid -lshlwapi -lgdiplus -ld2d1 -ldwrite -ldwmapi -lwindowscodecs -ld3d11 -ldxgi -ldcomp -lgdi32 -ladvapi32"
windres -I assets assets/app.rc -O coff -o build-local/app.obj || goto failed
g++ %flags% -s -municode -mwindows src/main.cpp build-local/app.obj -o dist/GravityDesk.exe %libs% || goto failed
copy /Y "dist\GravityDesk.exe" "GravityDesk.exe" >nul || goto failed
for %%f in (Install.cmd Uninstall.cmd README.md) do copy /Y "%%f" "dist\%%f" >nul
if /I not "%~1"=="test" goto done
g++ %flags% tests/physics.cpp -o build-local/test_physics.exe || goto failed
g++ %flags% tests/panel.cpp build-local/app.obj -o build-local/test_panel.exe %libs% || goto failed
g++ %flags% tests/windows.cpp build-local/app.obj -o build-local/test_windows.exe %libs% || goto failed
g++ %flags% tests/desktop.cpp -o build-local/test_desktop.exe %libs% || goto failed
g++ %flags% tests/effects.cpp -o build-local/test_effects.exe %libs% || goto failed
g++ %flags% tests/motion.cpp build-local/app.obj -o build-local/test_motion.exe %libs% || goto failed
g++ %flags% tests/menucheck.cpp -o build-local/menucheck.exe %libs% || goto failed
g++ %flags% tests/drop.cpp -o build-local/drop.exe %libs% || goto failed
g++ %flags% tests/updates.cpp build-local/app.obj -o build-local/updates.exe %libs% || goto failed
build-local\test_physics.exe || goto failed
build-local\test_panel.exe || goto failed
build-local\test_windows.exe || goto failed
build-local\test_desktop.exe || goto failed
build-local\test_effects.exe || goto failed
build-local\test_motion.exe || goto failed
:done
popd
echo Built dist\GravityDesk.exe
exit /b 0
:failed
popd
echo Build or test failed.
exit /b 1


