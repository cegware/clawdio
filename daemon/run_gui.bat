@echo off
chcp 65001 >nul
echo Instalacao de dependencias do Daemon...
pip install -r requirements.txt
echo.
echo Iniciando ClawdIO (GUI)...
python gui\app_gui.py
if errorlevel 1 (
    echo.
    echo ClawdIO encerrou com erro.
    pause
)
