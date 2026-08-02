@echo off
chcp 65001 >nul
echo Instalacao de dependencias do Daemon...
pip install -r requirements.txt
echo.
echo Iniciando Painel de Controle ClawdIO...
python cli.py
pause
