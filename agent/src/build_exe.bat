@echo off
setlocal
cd /d "%~dp0"
if not exist .venv (
  py -m venv .venv
)
call .venv\Scripts\activate
python -m pip install --upgrade pip
pip install -r requirements.txt
pyinstaller --noconfirm --onefile --windowed --icon display_icon.ico --name minidash_agent_v1_2 agent.py
echo.
echo EXE generado en dist\minidash_agent_v1_2.exe
pause
