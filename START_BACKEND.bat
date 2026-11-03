@echo off
rem ==================================================================
rem  EVE backend in this window (python -m eve_backend). Keep it open while
rem  you talk to EVE; close it or press Ctrl+C to stop. START_DASHBOARD.bat
rem  also starts the backend, hidden, when it is not running yet.
rem ==================================================================
setlocal
cd /d "%~dp0backend"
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
%PY% -m eve_backend

:end
echo.
pause
