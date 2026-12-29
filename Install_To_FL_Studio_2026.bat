@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\install_to_fl2026.ps1"
exit /b %errorlevel%
