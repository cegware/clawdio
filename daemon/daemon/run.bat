@echo off
echo Instalação de dependências do Daemon...
pip install -r requirements.txt
echo.
echo Iniciando ClawdIO Daemon...
python daemon.py
pause
