# STM32 + ESP32-S3 Biomedical Pressure Telemetry System

<p align="left">
  <img src="https://img.shields.io/badge/MCU-STM32F103RCT6_(Bare--Metal_C11)-03234B?style=flat-square" alt="STM32F103RCT6" />
  <img src="https://img.shields.io/badge/Gateway-ESP32--S3_(ESP--IDF_FreeRTOS)-E7352C?style=flat-square" alt="ESP32-S3" />
  <img src="https://img.shields.io/badge/Backend-FastAPI_+_WebSocket_+_SQLite-009688?style=flat-square" alt="FastAPI" />
  <img src="https://img.shields.io/badge/Frontend-Offline_HTML5_Canvas-2563EB?style=flat-square" alt="Offline HTML5" />
  <img src="https://img.shields.io/badge/License-MIT-4B5563?style=flat-square" alt="MIT License" />
</p>

**Language:** **English** | [Tiếng Việt](README.vi.md)

An end-to-end embedded biomedical engineering prototype for real-time cuff pressure acquisition, on-device LCD rendering, fixed-point signal filtering, and local Wi-Fi telemetry streaming. The system spans three layers: bare-metal **STM32F103RCT6** sensor acquisition, an **ESP32-S3** FreeRTOS HTTP gateway, and a zero-CDN **FastAPI + WebSocket** live dashboard.

> [!WARNING]
> **Academic Bench Prototype Only (Not a Medical Device)**
> This repository is an educational biomedical engineering prototype. It does not control an air pump or safety exhaust valve, and it is not clinically calibrated or certified. Do not use this hardware or software for medical diagnosis or human blood pressure measurement without validated hardware calibration and independent physical pressure-relief safeguards.

---

## System Architecture

```mermaid
flowchart LR
    subgraph Node1["1. Acquisition & Display Node (STM32F103RCT6)"]
        S["AGR12040C00\nPressure Sensor"] -->|"I2C1 (PB6/PB7)\n10 kHz, 3-byte + XOR CRC"| MCU["Bare-Metal C11 Firmware\nMedian + MA3 + Q8 EMA\n30s Capture & Stats"]
        BTN["Pushbuttons\nPB0 START / PB1 STOP / PB10 RESET"] --> MCU
        MCU -->|"SPI1 (PA5/PA7)\n2 MHz, Dirty-Rect Redraw"| LCD["ST7789 240x240 TFT\nJARVIS V10 UI"]
    end

    subgraph Node2["2. Wi-Fi Gateway (ESP32-S3 / ESP-IDF)"]
        MCU -->|"USART1 TX (PA9) -> UART2 RX (GPIO1)\n115200 8N1: P:val / R:sys,dia,pulse"| UART["uart_reader_task\n(FreeRTOS Prio 10)"]
        UART -->|"xQueueOverwrite\n(1-slot fresh queue)"| HTTP["sender_task\n(FreeRTOS Prio 5)\nHTTP/1.1 Keep-Alive"]
    end

    subgraph Node3["3. Local Telemetry Server & Web UI"]
        HTTP -->|"Wi-Fi LAN POST\n/api/pressure & /api/result\nHeader: X-API-Key"| API["FastAPI + Uvicorn\nCalibration & Oscillometric Est."]
        API --> DB[("SQLite\nmeasurements")]
        API -->|"WebSocket /ws\n+ /api/state"| UI["Offline HTML5 Canvas UI\nLive Waveform & AHA Reference"]
    end
```

---

## Engineering Highlights

- **Zero-HAL Bare-Metal STM32 Firmware (`5.75 KB` Flash, `17.8 KB` RAM):** Built with `-ffreestanding -nostdlib`, custom vector table (`startup.c`), and linker script (`stm32f103rct6.ld`) directly targeting Cortex-M3 registers at 8 MHz HSI.
- **Custom Peripheral Drivers:**
  - **I2C1 (`agr12.c`):** Implements the STM32F1 RM0008 `N=3` master-receiver polling sequence with bus timeout recovery, XOR checksum validation, and raw range checks for the AGR12040C00 sensor (`0x50`).
  - **SPI1 (`st7789.c`):** Drives a 240x240 RGB565 TFT LCD with a compact 5x7 glyph engine and partial dirty-rectangle redraws so live readouts and the 30-second cuff trend graph update without screen flicker.
- **Fixed-Point Signal Processing & Host Regression Suite:**
  - Three-stage integer filter (`filter.c`): 3-point median filter -> 3-point moving average -> Q8 fixed-point EMA.
  - Oscillometric research module (`bp_live.c`) with centered local linear regression detrending, peak-to-trough amplitude envelopes, 50% SYS / 70% DIA characteristic ratios around MAP, inter-beat pulse extraction, and 6 host-runnable C unit tests (`research/`).
- **Non-Blocking ESP32-S3 FreeRTOS Gateway:** Decouples UART frame parsing (`uart_reader_task`, priority 10) from network I/O (`sender_task`, priority 5) via single-slot `xQueueOverwrite` queues. Combined with `WIFI_PS_NONE` and persistent HTTP/1.1 Keep-Alive connections, network jitter never stalls serial framing or buffers stale telemetry.
- **Offline Real-Time Web Dashboard:** Single-file HTML/CSS/Canvas frontend served by FastAPI with zero external CDN dependencies. Streams sensor telemetry over WebSockets (`/ws`), persists completed cycles in SQLite, supports one-click software tare (`/api/tare`), and includes a built-in server simulator so the web stack can be evaluated without physical hardware.

---

## Repository Structure

```text
stm32-esp32-bp-monitor/
├── firmware/
│   ├── stm32-jarvis/          # Main bare-metal STM32F103RCT6 firmware (JARVIS V10 UI + DSP + UART)
│   │   ├── Inc/               # Register map (hw.h), sensor, LCD, filter, and BP algorithm headers
│   │   ├── Src/               # Bare-metal drivers, signal pipeline, and 30s state machine
│   │   ├── research/          # 6 host-compiled C unit/regression tests for oscillometric algorithms
│   │   ├── Makefile           # arm-none-eabi-gcc build and OpenOCD flash targets
│   │   ├── build_stm32.ps1    # Direct Windows build script (no make required)
│   │   └── BUILD_AND_FLASH_STM32.ps1
│   ├── stm32-uart-legacy/     # Earlier offset-0 STM32 UART streaming firmware (baseline reference)
│   └── esp32-gateway/         # ESP-IDF FreeRTOS UART-to-HTTP Wi-Fi bridge (ESP32-S3)
│       ├── main/              # main.c (dual-task FreeRTOS) and Kconfig.projbuild
│       ├── CMakeLists.txt
│       └── sdkconfig.defaults
├── server/                    # Local FastAPI + WebSocket + SQLite telemetry backend & offline UI
│   ├── static/index.html      # Self-contained HTML5 Canvas dashboard (no CDN)
│   ├── app.py                 # REST endpoints, WebSocket broadcaster, SQLite storage, simulator
│   ├── run.py                 # Uvicorn entry point (0.0.0.0:8000)
│   ├── requirements.txt
│   ├── START_BP_MONITOR.bat
│   └── start_windows.bat
├── .gitignore                 # Excludes sdkconfig (Wi-Fi/token), build/, caches, and local DBs
├── LICENSE                    # MIT License
├── README.md                  # English documentation
└── README.vi.md               # Vietnamese documentation
```

---

## Hardware Pinout & Wiring

All logic interfaces operate at **3.3 V** with a shared **GND**. Use a bidirectional level shifter on I2C1 if the AGR12040C00 breakout uses 5 V pull-ups.

| Subsystem | Peripheral | Pin Mapping | Configuration |
| :--- | :--- | :--- | :--- |
| **AGR12040C00 Pressure Sensor** | STM32 `I2C1` | `PB6` (SCL), `PB7` (SDA) | 10 kHz Standard Mode, address `0x50`, cmd `0xAC 0x12` |
| **ST7789 240x240 TFT LCD** | STM32 `SPI1` + GPIO | `PA5` (SCK), `PA7` (MOSI), `PA4` (CS), `PA3` (DC), `PA2` (RES) | 2 MHz Mode 0, 16-bit RGB565, VCC/BLK 3.3 V |
| **User Controls (Active LOW)** | STM32 `GPIOB` | `PB0` (START), `PB1` (STOP), `PB10` (RESET) | Normally-open buttons to GND, internal pull-ups, polled debounce |
| **STM32 -> ESP32-S3 Link** | `USART1` -> `UART2` | STM32 `PA9` (TX) -> ESP32-S3 `GPIO1` (RX), shared `GND` | 115200 baud, 8N1 (optional `PA10` <-> `GPIO2`) |
| **SWD Programmer** | ST-Link V2 | `PA13` (SWDIO), `PA14` (SWCLK), `GND` | Flashed at `0x08000000` via OpenOCD |

---

## Telemetry Protocol & API Reference

### 1. STM32 -> ESP32-S3 Serial Protocol (115200 8N1, ASCII)

| Frame Format | Trigger | Example | Description |
| :--- | :--- | :--- | :--- |
| `P:<mmHg>\n` | Each valid sensor sample during `MEASURING` | `P:123.4\n` | Real-time cuff pressure in mmHg (`-100.0` to `400.0`) |
| `R:<sys>,<dia>,<pulse>\n` | End of 30-second capture window | `R:124,78,72\n` | Summary statistics frame (transmitted twice for reliability) |

### 2. ESP32-S3 -> FastAPI HTTP & WebSocket Interface

| Method / Route | Auth | Purpose |
| :--- | :--- | :--- |
| `GET /` | None | Serves the offline HTML5 Canvas dashboard (`server/static/index.html`) |
| `WS /ws` | None | Real-time push stream for live pressure packets and completed results |
| `GET /api/state` | None | Snapshot of latest reading, last 120 samples, recent history, and demo state |
| `GET /api/history` | None | Returns up to 50 stored records from SQLite |
| `POST /api/pressure` | `X-API-Key` | Ingests `{"device_id", "t_ms", "pressure_mmhg", "demo"}` from ESP32-S3 |
| `POST /api/result` | `X-API-Key` | Stores `{"device_id", "sys_mmhg", "dia_mmhg", "pulse_bpm", "demo"}` |
| `POST /api/tare` | None | Zeroes live sensor offset against the latest raw pressure sample |
| `POST /api/demo/start` / `stop` | None | Starts or stops the built-in 29-second pressure curve simulator |

---

## Quick Start

### 1. Preview the Web Dashboard Locally (No Hardware Needed)

You can run the full FastAPI server and watch the real-time Canvas dashboard locally in under a minute:

```bash
cd server
python -m venv .venv
# Windows PowerShell:
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe run.py
# Linux / macOS:
# .venv/bin/python -m pip install -r requirements.txt
# .venv/bin/python run.py
```

Open `http://127.0.0.1:8000` in your browser, then trigger the built-in simulator from another terminal:

```bash
curl -X POST http://127.0.0.1:8000/api/demo/start
```

Or send a single test telemetry packet directly:

```bash
curl -X POST http://127.0.0.1:8000/api/pressure \
  -H "Content-Type: application/json" \
  -H "X-API-Key: bp-local-demo-token" \
  -d '{"device_id":"TEST_PC","t_ms":1000,"pressure_mmhg":120.5,"demo":true}'
```

### 2. Build STM32 Firmware & Run Host C Unit Tests

Requires **GNU Arm Embedded Toolchain (`arm-none-eabi-gcc`)** for firmware builds and host **GCC** for C unit tests.

```powershell
# Build STM32 JARVIS V10 firmware (Windows PowerShell)
cd firmware\stm32-jarvis
.\build_stm32.ps1

# Or with Make + OpenOCD (Linux / macOS / MSYS2)
make clean && make
make flash
```

Run the host regression tests for the signal processing and statistics module:

```bash
cd firmware/stm32-jarvis
gcc -std=gnu11 -Wall -Wextra -IInc Src/bp_live.c research/test_v9.c -o test_v9 && ./test_v9
gcc -std=gnu11 -IInc Src/bp_live.c research/test_bp_live.c -lm -o test_bp_live && ./test_bp_live
```

### 3. Configure & Flash ESP32-S3 Gateway

Requires **ESP-IDF** (tested with ESP-IDF v6.1 in VS Code). See [firmware/esp32-gateway/README.md](firmware/esp32-gateway/README.md) for detailed VS Code steps and troubleshooting.

```bash
cd firmware/esp32-gateway
idf.py set-target esp32s3
idf.py menuconfig   # Configure "BP Monitor: local web test" (Wi-Fi, LAN IP URL, API token)
idf.py build
idf.py -p COM5 flash monitor
```

> [!IMPORTANT]
> Never commit `firmware/esp32-gateway/sdkconfig` or `sdkconfig.old`. They store your local Wi-Fi credentials and API token, and are excluded via `.gitignore`. When running the server on a shared LAN, override the default token via `BP_API_TOKEN` before starting `run.py`.

---

## Build Footprint & Test Verification

Verified locally with `arm-none-eabi-gcc 10.3.1` (`-Os -Wall -Wextra`) and host `gcc`:

| Target | `text` (B) | `data` (B) | `bss` (B) | Flash Total | RAM Total | Status |
| :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| `firmware/stm32-jarvis` | 5,868 | 20 | 18,172 | **5,888 B** (5.75 KB) | **18,192 B** (17.8 KB) | 0 warnings |
| `firmware/stm32-uart-legacy` | 3,640 | 24 | 1,576 | **3,664 B** (3.58 KB) | **1,600 B** (1.56 KB) | 0 warnings |
| `research/` C Test Suite (6 tests) | - | - | - | Host binary | Host binary | **6 / 6 PASS** |
| `server/app.py` & `run.py` | - | - | - | Python 3.13 | - | Syntax verified |

---

## License

Released under the [MIT License](LICENSE).
