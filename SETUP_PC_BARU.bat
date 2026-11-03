@echo off
rem ==================================================================
rem  First setup on a new PC: checks Python, installs the backend's Python
rem  packages, makes backend\.env from .env.example if missing, asks whether to install the backend
rem  autostart (INSTALL_AUTOSTART.bat) and starts the dashboard.
rem  The API key is never shown here: fill it in backend\.env yourself.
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
echo [GAGAL] Python 3 belum terpasang.
echo Unduh dari https://www.python.org/downloads/ dan centang "Add python.exe to PATH" saat instalasi.
echo Setelah itu jalankan file ini lagi.
goto end

:havepy
echo [1/4] Python ditemukan. Memasang paket backend...
%PY% -m pip install -r backend\requirements.txt
if errorlevel 1 (
  echo [GAGAL] pip install gagal. Cek koneksi internet, lalu jalankan file ini lagi.
  goto end
)

echo [2/4] Mengecek backend\.env...
if exist "backend\.env" (
  echo backend\.env sudah ada.
) else if exist ".env.example" (
  copy ".env.example" "backend\.env" >nul
  echo backend\.env dibuat dari .env.example.
  echo PENTING: buka backend\.env dengan Notepad dan isi OPENAI_API_KEY sendiri, lalu simpan.
  notepad "backend\.env"
) else (
  echo [PERINGATAN] backend\.env dan .env.example tidak ada. Backend butuh backend\.env dengan OPENAI_API_KEY.
)

echo [3/4] Autostart: backend menyala sendiri setiap kali login ke Windows (bisa dicopot dengan UNINSTALL_AUTOSTART.bat).
choice /c YN /m "Pasang autostart?"
if errorlevel 2 (
  echo Autostart tidak dipasang. Bisa dipasang nanti dengan INSTALL_AUTOSTART.bat.
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\install_backend_autostart.ps1"
  if errorlevel 1 echo [PERINGATAN] Autostart gagal dipasang. Coba lagi dengan INSTALL_AUTOSTART.bat.
)

echo [4/4] Menjalankan dashboard...
call "%~dp0START_DASHBOARD.bat"
exit /b

:end
echo.
pause
