# Removes the "EVE Backend" logon task (install_backend_autostart.ps1). A backend that is running keeps
# running until it is stopped (dashboard Stop, or closing python.exe).
#   powershell -ExecutionPolicy Bypass -File tools\uninstall_backend_autostart.ps1
$task = Get-ScheduledTask -TaskName 'EVE Backend' -ErrorAction SilentlyContinue
if (-not $task) { Write-Host "Task 'EVE Backend' is not installed."; exit 0 }
Stop-ScheduledTask -TaskName 'EVE Backend' -ErrorAction SilentlyContinue
Unregister-ScheduledTask -TaskName 'EVE Backend' -Confirm:$false
Write-Host "Removed task 'EVE Backend'."
