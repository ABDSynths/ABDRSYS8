@echo off
setlocal
if defined EMSDK if exist "%EMSDK%\emsdk_env.bat" call "%EMSDK%\emsdk_env.bat"
cd /d "%~dp0"
if not exist build_wasm mkdir build_wasm
call emcmake cmake -G Ninja -S . -B build_wasm -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build build_wasm --target abdrsys8_dsp
if errorlevel 1 exit /b 1
if not exist "..\WebUI\src\wasm" mkdir "..\WebUI\src\wasm"
copy /Y "build_wasm\abdrsys8_dsp.*" "..\WebUI\src\wasm\" >nul
node "%~dp0..\..\ABDShared\Scripts\abd-tools.mjs" wasm:stamp --repo "%~dp0.." --write
if errorlevel 1 exit /b 1
echo [OK] WASM built for ABDRSYS8
