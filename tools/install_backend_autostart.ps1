# Starts the EVE backend by itself at each Windows logon (Task Scheduler task "EVE Backend").
#   powershell -ExecutionPolicy Bypass -File tools\install_backend_autostart.ps1
# The task runs `pythonw tools\dashboard_server.py --backend-watchdog`: no window, no web server. It starts
# `python -m eve_backend` hidden and restarts it within 15 s if it stops. Stop on the dashboard turns the
# watchdog off until Start. Log: backend\logs\backend.log. Remove with uninstall_backend_autostart.ps1.
# Current user only, no admin rights needed.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$python = (Get-Command python -ErrorAction SilentlyContinue).Source
if (-not $python -or $python -like '*WindowsApps*') {
    Write-Error 'Python not found on PATH (install it from python.org and tick "Add python.exe to PATH").'
}
$pythonw = Join-Path (Split-Path $python) 'pythonw.exe'
if (-not (Test-Path $pythonw)) { Write-Error "pythonw.exe not found next to $python" }

$action = New-ScheduledTaskAction -Execute $pythonw -Argument "`"$root\tools\dashboard_server.py`" --backend-watchdog" -WorkingDirectory $root
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable `
    -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1) -MultipleInstances IgnoreNew
Register-ScheduledTask -TaskName 'EVE Backend' -Action $action -Trigger $trigger -Settings $settings `
    -Description 'EVE companion robot backend (python -m eve_backend), kept running by tools\dashboard_server.py --backend-watchdog' -Force | Out-Null
Start-ScheduledTask -TaskName 'EVE Backend'
Write-Host "Installed: task 'EVE Backend' runs at logon and is started now. Log: $root\backend\logs\backend.log"
