@echo off
cd /d "%~dp0"
python -m pip install -q -r launcher\requirements.txt
python build_release.py
pause
