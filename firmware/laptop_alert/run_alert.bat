@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0alert_listener.ps1" %*
pause
