@echo off
rem O mesmo que o COMPILE SEU NFS MW.exe, para quando o Windows ou o antivirus nao deixa o .exe abrir.
cd /d "%~dp0..\.."
start "" powershell.exe -NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File "port\montador\janela.ps1" "%~1"
