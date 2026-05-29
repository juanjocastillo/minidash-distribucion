@echo off
set VER=%1
if "%VER%"=="" set VER=minidash_agent_custom
cd /d "%~dp0..\agent\src"
pyinstaller --noconfirm --clean --onefile --windowed --icon display_icon.ico --name %VER% agent.py
pause
