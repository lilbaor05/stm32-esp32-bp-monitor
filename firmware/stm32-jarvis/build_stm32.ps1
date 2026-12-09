# Build STM32F103RCT6 firmware directly with GNU Arm Embedded Toolchain.
# No 'make' command required. Place this file next to Makefile.
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
if (-not (Test-Path -LiteralPath '.\Makefile')) {
    throw 'Khong thay Makefile. Hay dat build_stm32.ps1 cung thu muc voi Makefile, Src, Inc.'
}
foreach ($tool in @('arm-none-eabi-gcc','arm-none-eabi-objcopy','arm-none-eabi-size')) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        throw "Khong tim thay $tool. Kiem tra PATH cua GNU Arm Embedded Toolchain."
    }
}
New-Item -ItemType Directory -Path 'build' -Force | Out-Null
$flags = @('-mcpu=cortex-m3','-mthumb','-std=gnu11','-Wall','-Wextra','-Os','-g','-ffreestanding','-fno-builtin','-ffunction-sections','-fdata-sections','-IInc')
$sources = @(
    @('startup.c','build\startup.o'),
    @('Src\hw.c','build\hw.o'),
    @('Src\st7789.c','build\st7789.o'),
    @('Src\agr12.c','build\agr12.o'),
    @('Src\filter.c','build\filter.o'),
    @('Src\bp_live.c','build\bp_live.o'),
    @('Src\main.c','build\main.o')
)
foreach ($entry in $sources) {
    Write-Host "Compiling $($entry[0])..."
    & arm-none-eabi-gcc @flags -c $entry[0] -o $entry[1]
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($entry[0])" }
}
Write-Host 'Linking pressure_stm32.elf...'
& arm-none-eabi-gcc 'build\startup.o' 'build\hw.o' 'build\st7789.o' 'build\agr12.o' 'build\main.o' 'build\filter.o' 'build\bp_live.o' '-mcpu=cortex-m3' '-mthumb' '-Tstm32f103rct6.ld' '-nostdlib' '-Wl,--gc-sections' '-Wl,-Map=build/pressure_stm32.map' '-lgcc' '-o' 'build\pressure_stm32.elf'
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& arm-none-eabi-size 'build\pressure_stm32.elf'
if ($LASTEXITCODE -ne 0) { throw 'Size check failed' }
& arm-none-eabi-objcopy '-O' 'binary' 'build\pressure_stm32.elf' 'build\pressure_stm32.bin'
if ($LASTEXITCODE -ne 0) { throw 'Binary generation failed' }
Write-Host ''
Write-Host 'BUILD THANH CONG: build\pressure_stm32.bin' -ForegroundColor Green
