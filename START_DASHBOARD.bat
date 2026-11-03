@echo off
rem ==================================================================
rem  EVE dashboard: monitor, settings (WiFi, backend) and firmware flashing.
rem   Starts a small local server and opens the dashboard in the browser
rem   (use Chrome or Edge: they have Web Serial). Then press "Connect EVE Main"
rem   and pick the board's COM port.
rem   Close the Arduino / PlatformIO serial monitor first: only one program
rem   can own a COM port.
rem ==================================================================
setlocal
cd /d "%~dp0"
set "PYTHONUTF8=1"

set "PY="
python --version >nul 2>&1
if not errorlevel 1 set "PY=python"
if defined PY goto havepy
py -3 --version >nul 2>&1
if not errorlevel 1 set "PY=py -3"
if defined PY goto havepy
echo [ERROR] Python 3 was not found.
echo Install it from https://www.python.org/downloads/ and tick "Add python.exe to PATH".
goto end

:havepy
schtasks /query /tn "EVE Backend" >nul 2>&1
if errorlevel 1 powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\install_backend_autostart.ps1"
echo Starting the EVE dashboard...  (close this window or press Ctrl+C to stop it)
echo.
%PY% "tools\dashboard_server.py" %*

:end
echo.
pause
