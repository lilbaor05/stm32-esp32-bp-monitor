@echo off
setlocal

title BP Monitor Launcher
cd /d "%~dp0"

if not exist "app.py" (
    echo [ERROR] Cannot find app.py.
    echo Put START_BP_MONITOR.bat inside the server folder.
    echo Current folder: %CD%
    pause
    exit /b 1
)

where python >nul 2>&1
if errorlevel 1 (
    echo [ERROR] Python was not found in PATH.
    echo Please verify that Python is installed and available in PowerShell.
    pause
    exit /b 1
)

echo =============================================
echo   BP Monitor - Starting local web server
echo =============================================
echo.
echo Server folder: %CD%
echo Web address: http://127.0.0.1:8000
echo Do not close the FastAPI window while presenting.
echo.

start "BP Monitor - FastAPI" cmd /k "python -m uvicorn app:app --host 0.0.0.0 --port 8000"
timeout /t 4 /nobreak >nul
start "" "http://127.0.0.1:8000"
exit /b 0
