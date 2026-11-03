@echo off
rem ==================================================================
rem  Removes the "EVE Backend" logon task (INSTALL_AUTOSTART.bat). A backend that
rem  is running keeps running until it is stopped (dashboard Stop).
rem ==================================================================
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\uninstall_backend_autostart.ps1"
echo Selesai: backend EVE tidak lagi menyala sendiri saat login.
echo.
pause
