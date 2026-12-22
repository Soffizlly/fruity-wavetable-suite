@echo off
cd /d "%~dp0.."
where python >nul 2>nul
if %ERRORLEVEL%==0 (
    python tools\sync_antigravity_chat.py %*
) else (
    py -3 tools\sync_antigravity_chat.py %*
)
if not %ERRORLEVEL%==0 (
    echo.
    pause
)
