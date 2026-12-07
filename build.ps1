# Build the PC simulator and its logic self-test with MinGW gcc.
#
#   .\build.ps1            build only
#   .\build.ps1 -Test      build and run logic self-test
#   .\build.ps1 -Run       build and start the interactive simulator
#   .\build.ps1 -Clean     remove the build directory
param(
    [switch]$Test,
    [switch]$Run,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Push-Location $root

try {
    if ($Clean) {
        Remove-Item -Recurse -Force 'build' -ErrorAction SilentlyContinue
    }
    New-Item -ItemType Directory -Force 'build' | Out-Null

    $cc = 'gcc'
    $cflags = @('-std=c11', '-Wall', '-Wextra', '-Wpedantic', '-O2', '-Iinc')

    $appSources = @(
        'src/battery.c',
        'src/led.c',
        'src/app_fsm.c',
        'src/hal_mock.c',
        'src/main.c'
    )
    $testSources = @(
        'src/battery.c',
        'src/led.c',
        'src/app_fsm.c',
        'tests/test_power_led.c'
    )

    Write-Host '==> compiling power_led.exe'
    & $cc @cflags @appSources -o 'build/power_led.exe'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host '==> compiling test_power_led.exe'
    & $cc @cflags @testSources -o 'build/test_power_led.exe'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if ($Test) {
        Write-Host '==> running logic self-test'
        & '.\build\test_power_led.exe'
        exit $LASTEXITCODE
    }

    if ($Run) {
        Write-Host '==> starting simulator (press q to quit)'
        & '.\build\power_led.exe'
    } else {
        Write-Host 'Done: build\power_led.exe (-Run to start, -Test to run self-test)'
    }
} finally {
    Pop-Location
}
