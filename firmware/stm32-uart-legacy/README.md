# STM32 UART -> ESP32-S3 -> FastAPI (test source, offset 0)

This folder was prepared from the uploaded `STM32F103RCT6_UART_to_ESP32S3_.rar`.
Only the 30.0 mmHg experimental display shift was disabled and its LCD label/comment updated. All original I2C, LCD, UART, button, startup and linker code is retained.

## Hardware
- STM32F103RCT6 PA9 / USART1_TX -> ESP32-S3 GPIO1 / UART2_RX, 3.3 V logic; common GND.
- STM32 PB0 = START, PB1 = STOP, PB10 = RESET.
- UART 115200 / 8N1. While measuring and receiving valid samples, send `P:123.4\n`.
- STM32 and ESP32-S3 must have a stable, properly rated power supply. Confirm wiring and power rails before flashing; do not combine multiple power inputs without verifying board design.
- This does not control a pressure-release mechanism. Do not use for medical measurement or on people without validated pressure safety and calibration.

## Build, flash in VS Code (Windows)
1. Open this folder in VS Code. Connect powered STM32 via ST-Link SWD.
2. Confirm `arm-none-eabi-gcc --version` works and OpenOCD under `C:\Espressif\tools\openocd-esp32` is installed.
3. Run in PowerShell terminal at this folder:
   `powershell -NoProfile -ExecutionPolicy Bypass -File .\BUILD_AND_FLASH_STM32.ps1`
4. Expect `Programming Finished`, `Verified OK`, `Resetting Target`.
5. Do not flash the old `.bin` file from the uploaded RAR. This folder deliberately has no `build` directory until a new build completes.

## ESP32 and web
- ESP32-S3 firmware (separate ESP-IDF project) should use UART2 RX GPIO1, 115200 baud, and connect to the same Wi-Fi as the laptop.
- Backend lives in `../../server`. Run `START_BP_MONITOR.bat` from that folder.
- ESP32 `CONFIG_BP_SERVER_URL` must match the *current* laptop Wi-Fi IP, such as `http://<LAPTOP-IP>:8000/api/pressure`; change and reflash ESP32 if that stored IP changed.
- Press START on STM32 to begin transmission. In ESP32 monitor, expect `STM32: ... mmHg` and `POST 200`. On server, expect `POST /api/pressure ... 200`.
- Web UI reads real device data via `/api/state` and `/ws`; the demo is not needed.
- Offset 0 merely prevents negative pressure caused by the earlier experimental subtraction. It does NOT validate physical readings or clinical blood pressure values.
