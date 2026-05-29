@echo off
set PORT=%1
if "%PORT%"=="" set PORT=COM10
cd /d "%~dp0..\firmware"
pio run -t upload --upload-port %PORT%
pause
