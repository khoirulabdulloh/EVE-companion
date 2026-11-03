@echo off
rem ==================================================================
rem  Starts the EVE backend by itself at every Windows logon (task "EVE Backend").
rem  Double-click once per PC; no admin rights needed.
rem  SETUP_PC_BARU.bat offers it too. Remove: UNINSTALL_AUTOSTART.bat.
rem ==================================================================
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\install_backend_autostart.ps1"
if errorlevel 1 (
  echo [GAGAL] Autostart backend tidak terpasang. Lihat pesan di atas.
) else (
  echo Selesai: backend EVE akan menyala sendiri setiap kali login ke Windows.
)
echo.
pause
