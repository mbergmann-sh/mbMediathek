@echo off
rem Builds the Windows installer with Qt 6 + MinGW 13 (see build-installer.ps1).
rem Double-click or run from a command prompt. Parameters are passed on, e.g.:
rem   build-installer.bat -QtDir C:\Qt\6.8.3\mingw_64 -MingwDir C:\Qt\Tools\mingw1310_64\bin -LzmaDir C:\msys64\mingw64
setlocal

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build-installer.ps1" %*
set RC=%ERRORLEVEL%
if "%RC%"=="0" (echo. & echo Installer: %~dp0..\Output)
pause
exit /b %RC%
