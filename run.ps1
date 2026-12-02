param(
    [ValidateSet('station','simulator','build','tests')][string]$Mode = 'station',
    [ValidateRange(1,255)][int]$Sysid = 1,
    [ValidateRange(1,255)][int]$Compid = 1
)
$ErrorActionPreference = 'Stop'
$portableRoot = $PSScriptRoot.Replace('\','/')
$linuxRoot = (wsl -d Debian -- wslpath -u $portableRoot).Trim()
if ($LASTEXITCODE -ne 0) { throw 'WSL Debian is required. See README.md for native Qt Creator build.' }
if ($Mode -eq 'build' -or !(Test-Path (Join-Path $PSScriptRoot 'build/station'))) {
    wsl -d Debian -- cmake -S $linuxRoot -B "$linuxRoot/build" -DCMAKE_BUILD_TYPE=Debug
    if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
    wsl -d Debian -- cmake --build "$linuxRoot/build" -j 4
    if ($LASTEXITCODE -ne 0) { throw 'Build failed' }
}
if ($Mode -eq 'build') { exit 0 }
if ($Mode -eq 'tests') {
    wsl -d Debian -- ctest --test-dir "$linuxRoot/build" --output-on-failure
} elseif ($Mode -eq 'simulator') {
    wsl -d Debian --cd $linuxRoot ./build/simulator
} else {
    wsl -d Debian --cd $linuxRoot ./build/station
}
exit $LASTEXITCODE
