@echo off
chcp 65001 >nul
title Montador do NFS Most Wanted
cd /d "%~dp0"
if not exist "ferramentas\python\python.exe" (
  echo Extraia o zip inteiro antes de abrir o Montar.bat.
  pause
  exit /b 1
)
"ferramentas\python\python.exe" "port\montador\montar.py" %*
echo.
pause
