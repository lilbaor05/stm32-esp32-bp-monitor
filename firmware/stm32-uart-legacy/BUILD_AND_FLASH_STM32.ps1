# Build and flash STM32F103RCT6 with ST-Link from VS Code (PowerShell)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

if (-not (Get-Command arm-none-eabi-gcc -ErrorAction SilentlyContinue)) {
    throw 'Cannot find arm-none-eabi-gcc in PATH. Open terminal configured for GNU Arm Toolchain.'
}

# Recompile first so the flashed ELF always reflects the current main.c.
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'build_stm32.ps1')
if ($LASTEXITCODE -ne 0) { throw 'STM32 build failed. Did not flash.' }

$root = 'C:\Espressif\tools\openocd-esp32'
if (-not (Test-Path -LiteralPath $root)) { throw "OpenOCD folder not found: $root" }
$exe = Get-ChildItem -LiteralPath $root -Recurse -Filter 'openocd.exe' -File -ErrorAction Stop | Select-Object -First 1
$cfg = Get-ChildItem -LiteralPath $root -Recurse -Filter 'stm32f1x.cfg' -File -ErrorAction Stop | Select-Object -First 1
if (-not $exe -or -not $cfg) { throw 'Cannot find openocd.exe or stm32f1x.cfg' }
$scripts = Split-Path (Split-Path $cfg.FullName -Parent) -Parent
if (-not (Test-Path (Join-Path $scripts 'interface\stlink.cfg'))) { throw 'Cannot find interface/stlink.cfg' }

Write-Host 'Flashing STM32 via ST-Link...' -ForegroundColor Cyan
& $exe.FullName -s $scripts -f 'interface/stlink.cfg' -f 'target/stm32f1x.cfg' -c 'program build/pressure_stm32.elf verify reset exit'
if ($LASTEXITCODE -ne 0) { throw 'OpenOCD flash/verify failed.' }
Write-Host 'FLASH/VERIFY COMPLETED. Inspect OpenOCD log above.' -ForegroundColor Green
