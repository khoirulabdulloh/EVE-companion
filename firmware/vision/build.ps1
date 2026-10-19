# Builds (and optionally flashes) the Vision firmware from a short path.
# ESP-IDF's component manager unpacks components inside the project folder,
# and the long OneDrive path exceeds Windows' 260-character limit. So this
# mirrors the project to C:\pio\nova-vision and runs PlatformIO there.
#
#   .\build.ps1                                  # build
#   .\build.ps1 -t upload --upload-port COM15     # build and flash
#   .\build.ps1 -t monitor --monitor-port COM15   # serial log
$dst = 'C:\pio\nova-vision'
robocopy $PSScriptRoot $dst /MIR /XD .pio managed_components /XF sdkconfig.nova_vision dependencies.lock build.ps1 /NFL /NDL /NJH /NJS | Out-Null
if ($LASTEXITCODE -ge 8) { Write-Error "robocopy failed ($LASTEXITCODE)"; exit 1 }

$env:PLATFORMIO_CORE_DIR = 'C:\pio'
Push-Location $dst
pio run -e nova_vision @args
$code = $LASTEXITCODE
Pop-Location

# Keep the resolved component versions with the sources.
if (Test-Path "$dst\dependencies.lock") { Copy-Item "$dst\dependencies.lock" $PSScriptRoot -Force }
exit $code
