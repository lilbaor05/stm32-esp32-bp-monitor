# STM32F103RCT6 + AGR12040C00 + ST7789 — 3 buttons (offline)

This version removes MODE and ZERO calibration. Buttons are START, STOP, RESET.

| Button | STM32 pin | Action |
|---|---|---|
| START | PB0 | Enters MEASURING, updates LCD only after a new valid sample |
| STOP | PB1 | Stops the display updates and holds last valid number, marked HOLD / NOT LIVE |
| RESET | PB10 | Returns to READY and sets LCD to 0.0, clears held display value; does **not** recalibrate the sensor |

Connect each **normally-open** pushbutton from its GPIO to GND. Internal pull-ups enabled; active LOW. PB11 (old MODE) is not used. The software uses polled debounce; don't connect button GPIOs to 5V.

Existing wiring unchanged:
- ST7789: PA5 SCL, PA7 SDA/MOSI, PA2 RES, PA3 DC, PA4 CS; VCC and BLK 3V3; GND common.
- AGR12040C00: I2C1 PB6 SCL, PB7 SDA; ensure proper level shifting for any 5V pull-ups.
- ST-Link: PA13 SWDIO, PA14 SWCLK, GND; optional NRST.

Build: `make clean && make && make flash`, or flash `build/pressure_stm32.bin` at `0x08000000` using STM32CubeProgrammer.

IMPORTANT: STOP only stops software display updating; it does not stop a pump, actuate a valve or release cuff pressure. A separate independent manual pressure-relief path is required. RESET returns the *display* to zero but does not zero or calibrate the physical pressure. The raw pressure model includes an experimental -70 mmHg offset that must NOT be treated as calibration or a clinical measurement. Not for use on people. ESP32-S3 Wi-Fi is separate; this STM32 firmware now transmits UART1 on PA9.

## Chi cap nhat vung so do tren LCD (2026-11-18)

- Khi khoi dong: `lcd_clear()` **chi mot lan** trong `draw_static_ui()`.
- Khi dang MEASURING: chi ve lai hinh chu nhat chua so ap suat (x=9,y=106,w=227,h=40) neu gia tri thay doi, hoac khi chuyen sang `NO DATA`. Khong xoa/to lai toan man hinh.
- Khi bam START/STOP/RESET: cap nhat rieng o `STATE`, `HOLD`, va gia tri neu can.
- Bo dem OK/CRC/I2C van duoc dem, nhung chi cap nhat LCD khi READY hoac STOPPED, de tranh nhap nhay trong khi do.
- Khong thay doi driver `agr12.c`, `st7789.c`, so chan nut hay cong thuc offset -70 mmHg.

Build: `make clean && make`; flash nhu truoc (`make flash` hoac STM32CubeProgrammer).


## UART STM32 -> ESP32-S3 (update 2026-11-19)

- STM32 PA9 (USART1 TX) -> ESP32-S3 GPIO1 (UART2 RX).
- STM32 GND <-> ESP32-S3 GND. UART logic 3.3 V only.
- PA10 (STM32 RX) and GPIO2 (ESP32-S3 TX) are optional; the firmware only needs one-way data.
- Baud 115200, 8N1, HSI/PCLK2=8 MHz. A change of STM32 clock needs a matching USART1_BRR change.
- After button START, each valid AGR12 sample causes one ASCII line `P:123.4\n` (signed if needed).
- READY/STOP/RESET do not send a new pressure line; STOP holds the last LCD value.
- ESP-IDF main.c must set UART_RX_PIN to GPIO_NUM_1, and parse lines starting with `P:`.
- The value forwarded is exactly `latest_base10` / 10 as displayed, not a validated blood pressure reading.
- Original numeric offset 300 tenths (30.0 mmHg) was **preserved**. The old 70 mmHg comment/LCD label were inconsistent; only those labels were corrected to 30.
- Original `Inc/`, other `Src/`, `startup.c`, linker script, and Makefile are otherwise unchanged.
- ST-Link: flash STM32 firmware using its usual workflow (`make clean && make && make flash` when arm-none-eabi-gcc/OpenOCD are installed).
- For safety, this does not control a pump/valve or guarantee pressure release. Do not use for human measurement or medical decisions without validated hardware, calibration, and safeguards.
