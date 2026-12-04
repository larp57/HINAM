@echo off
setlocal
cd /d "%~dp0"
where g++ >nul 2>nul
if errorlevel 1 (
  echo GCC was not found. Add C:\msys64\mingw64\bin to PATH.
  exit /b 1
)
cmake --preset gcc-release
if errorlevel 1 exit /b 1
cmake --build --preset gcc-release --parallel
if errorlevel 1 exit /b 1
build\gcc-release\hinam_tests.exe
if errorlevel 1 exit /b 1
cmake --install build/gcc-release --prefix app
if errorlevel 1 exit /b 1
echo Ready: app\HINAM.exe
