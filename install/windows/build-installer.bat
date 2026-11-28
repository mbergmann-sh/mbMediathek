@echo off
rem Builds the Windows installer (see build-installer.ps1).
rem Double-click or run from a command prompt. Parameters are passed on, e.g.:
rem   build-installer.bat -QtDir C:\Qt\6.8.3\msvc2022_64 -LzmaDir C:\vcpkg\installed\x64-windows
setlocal

where cl.exe >nul 2>nul
if errorlevel 1 (
    rem Load the Visual Studio x64 build environment if it is not active yet.
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VSDIR=%%i"
    if defined VSDIR call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
)

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-installer.ps1" %*
set RC=%ERRORLEVEL%
if "%RC%"=="0" (echo. & echo Installer: %~dp0..\Output)
pause
exit /b %RC%
