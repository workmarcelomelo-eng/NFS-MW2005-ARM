@echo off
cd /d "%~dp0"
if not exist "ferramentas\python\python.exe" (
  echo Extraia o zip inteiro para uma pasta antes de abrir este arquivo.
  pause
  exit /b 1
)
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "port\montador\janela.ps1" "%~1"
