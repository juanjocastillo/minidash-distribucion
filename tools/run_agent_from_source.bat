@echo off
cd /d "%~dp0..\agent\src"
pip install -r requirements.txt
python agent.py
pause
