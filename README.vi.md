# Hệ thống Thu thập và Truyền dữ liệu Áp suất Y sinh (STM32 + ESP32-S3 + FastAPI)

<p align="left">
  <img src="https://img.shields.io/badge/MCU-STM32F103RCT6_(Bare--Metal_C11)-03234B?style=flat-square" alt="STM32F103RCT6" />
  <img src="https://img.shields.io/badge/Gateway-ESP32--S3_(ESP--IDF_FreeRTOS)-E7352C?style=flat-square" alt="ESP32-S3" />
  <img src="https://img.shields.io/badge/Backend-FastAPI_+_WebSocket_+_SQLite-009688?style=flat-square" alt="FastAPI" />
  <img src="https://img.shields.io/badge/Frontend-Offline_HTML5_Canvas-2563EB?style=flat-square" alt="Offline HTML5" />
  <img src="https://img.shields.io/badge/License-MIT-4B5563?style=flat-square" alt="MIT License" />
</p>

**Ngôn ngữ:** [English](README.md) | **Tiếng Việt**

Nguyên mẫu hệ thống nhúng y sinh hoàn chỉnh gồm 3 tầng: vi điều khiển **STM32F103RCT6** lập trình thanh ghi trực tiếp (bare-metal C) để đọc cảm biến áp suất và hiển thị TFT LCD, gateway **ESP32-S3** chạy FreeRTOS chuyển tiếp dữ liệu qua Wi-Fi, và máy chủ **FastAPI + WebSocket** hiển thị biểu đồ thời gian thực hoàn toàn offline.

> [!WARNING]
> **Nguyên mẫu nghiên cứu học thuật (Không phải thiết bị y tế)**
> Dự án này phục vụ mục đích học tập và trình diễn kỹ thuật nhúng. Hệ thống chưa điều khiển bơm khí hay van xả an toàn, chưa hiệu chuẩn lâm sàng. Không sử dụng trực tiếp để chẩn đoán y khoa hoặc đo trên người nếu chưa có kiểm định hiệu chuẩn và cơ chế xả áp an toàn độc lập.

---

## Kiến trúc hệ thống

```mermaid
flowchart LR
    subgraph Node1["1. Tầng thu thập & hiển thị (STM32F103RCT6)"]
        S["Cảm biến áp suất\nAGR12040C00"] -->|"I2C1 (PB6/PB7)\n10 kHz, 3 byte + XOR CRC"| MCU["Firmware Bare-Metal C11\nLọc Median + MA3 + Q8 EMA\nThu mẫu & thống kê 30 giây"]
        BTN["Nút nhấn vật lý\nPB0 START / PB1 STOP / PB10 RESET"] --> MCU
        MCU -->|"SPI1 (PA5/PA7)\n2 MHz, vẽ lại cục bộ"| LCD["Màn hình ST7789 240x240\nGiao diện JARVIS V10"]
    end

    subgraph Node2["2. Tầng truyền thông Wi-Fi (ESP32-S3 / ESP-IDF)"]
        MCU -->|"USART1 TX (PA9) -> UART2 RX (GPIO1)\n115200 8N1: P:val / R:sys,dia,pulse"| UART["uart_reader_task\n(FreeRTOS Prio 10)"]
        UART -->|"xQueueOverwrite\n(hàng đợi 1 phần tử mới nhất)"| HTTP["sender_task\n(FreeRTOS Prio 5)\nHTTP/1.1 Keep-Alive"]
    end

    subgraph Node3["3. Máy chủ cục bộ & Giao diện Web"]
        HTTP -->|"POST qua Wi-Fi LAN\n/api/pressure & /api/result\nHeader: X-API-Key"| API["FastAPI + Uvicorn\nBù offset & ước lượng dao động"]
        API --> DB[("SQLite\nmeasurements")]
        API -->|"WebSocket /ws\n+ /api/state"| UI["Dashboard HTML5 Canvas Offline\nBiểu đồ sóng & tham chiếu AHA"]
    end
```

---

## Điểm nhấn kỹ thuật

- **Firmware STM32F103RCT6 Bare-Metal (`5.75 KB` Flash, `17.8 KB` RAM):** Biên dịch bằng `-ffreestanding -nostdlib` với `startup.c` và linker script `stm32f103rct6.ld` tự viết, thao tác trực tiếp thanh ghi Cortex-M3 chạy HSI 8 MHz (không phụ thuộc HAL).
- **Trình điều khiển ngoại vi tự xây dựng:**
  - **I2C1 (`agr12.c`):** Triển khai đúng chuỗi nhận `N=3` byte theo tài liệu RM0008 của STM32F1, có cơ chế reset bus khi timeout, kiểm tra checksum XOR và giới hạn dải đo cho cảm biến AGR12040C00 (`0x50`).
  - **SPI1 (`st7789.c`):** Điều khiển màn hình TFT 240x240 RGB565 với bộ ký tự 5x7 gọn nhẹ, chỉ xóa/vẽ lại vùng thay đổi (dirty rectangle) để loại bỏ hiện tượng nhấp nháy khi hiển thị đồ thị xu hướng 30 giây.
- **Xử lý tín hiệu số điểm cố định & Bộ kiểm thử C trên máy tính:**
  - Chuỗi lọc 3 tầng (`filter.c`): lọc trung vị 3 điểm -> trung bình trượt 3 điểm -> lọc EMA điểm cố định Q8.
  - Mô-đun nghiên cứu dao động ký (`bp_live.c`): khử đường nền bằng hồi quy tuyến tính cục bộ, tách biên độ đỉnh-đáy, xác định tỷ lệ biên độ 50% SYS / 70% DIA quanh MAP, tính nhịp mạch và kèm 6 bộ test hồi quy viết bằng C (`research/`).
- **Gateway ESP32-S3 FreeRTOS không chặn (Non-blocking):** Tách biệt task đọc UART ưu tiên cao (`uart_reader_task`, prio 10) và task gửi HTTP (`sender_task`, prio 5) qua hàng đợi ghi đè `xQueueOverwrite` kích thước 1. Kết hợp `WIFI_PS_NONE` và kết nối HTTP/1.1 Keep-Alive giúp độ trễ mạng không làm nghẽn nhận khung UART.
- **Dashboard Web hoàn toàn offline:** Một file HTML5/Canvas duy nhất, không dùng CDN ngoài. Cập nhật dữ liệu thời gian thực qua WebSocket (`/ws`), lưu lịch sử vào SQLite, hỗ trợ nút **Về 0** (`/api/tare`) bù điểm không phần mềm, và tích hợp chế độ mô phỏng sẵn trên server để chạy thử không cần phần cứng.

---

## Cấu trúc thư mục

```text
stm32-esp32-bp-monitor/
├── firmware/
│   ├── stm32-jarvis/          # Firmware STM32F103RCT6 chính (UI JARVIS V10 + lọc DSP + UART)
│   │   ├── Inc/               # Thanh ghi phần cứng (hw.h), driver và thuật toán
│   │   ├── Src/               # Mã nguồn driver I2C/SPI/UART, lọc số, máy trạng thái 30 giây
│   │   ├── research/          # 6 file kiểm thử C chạy trực tiếp trên PC
│   │   ├── Makefile           # Build với arm-none-eabi-gcc và nạp OpenOCD
│   │   ├── build_stm32.ps1    # Script build PowerShell không cần make
│   │   └── BUILD_AND_FLASH_STM32.ps1
│   ├── stm32-uart-legacy/     # Bản firmware STM32 truyền UART offset 0 (phiên bản trước)
│   └── esp32-gateway/         # Firmware ESP-IDF FreeRTOS (ESP32-S3) chuyển tiếp UART -> HTTP
│       ├── main/              # main.c và Kconfig.projbuild
│       ├── CMakeLists.txt
│       └── sdkconfig.defaults
├── server/                    # Máy chủ FastAPI + WebSocket + SQLite và giao diện web
│   ├── static/index.html      # Dashboard HTML5 Canvas offline
│   ├── app.py                 # REST API, WebSocket, SQLite, trình giả lập demo
│   ├── run.py                 # Khởi chạy Uvicorn (0.0.0.0:8000)
│   ├── requirements.txt
│   ├── START_BP_MONITOR.bat
│   └── start_windows.bat
├── .gitignore                 # Loại trừ sdkconfig (Wi-Fi/token), thư mục build/, cache và file DB
├── LICENSE                    # Giấy phép MIT
├── README.md                  # Tài liệu tiếng Anh
└── README.vi.md               # Tài liệu tiếng Việt
```

---

## Sơ đồ nối dây phần cứng

Toàn bộ giao tiếp dùng mức logic **3.3 V** và nối chung **GND**. Cần mạch chuyển mức (level shifter) trên I2C1 nếu module cảm biến dùng điện trở kéo lên 5 V.

| Khối chức năng | Ngoại vi | Chân kết nối | Cấu hình |
| :--- | :--- | :--- | :--- |
| **Cảm biến AGR12040C00** | STM32 `I2C1` | `PB6` (SCL), `PB7` (SDA) | 10 kHz Standard Mode, địa chỉ `0x50`, lệnh `0xAC 0x12` |
| **Màn hình ST7789 240x240** | STM32 `SPI1` + GPIO | `PA5` (SCK), `PA7` (MOSI), `PA4` (CS), `PA3` (DC), `PA2` (RES) | 2 MHz Mode 0, RGB565 16-bit, nguồn 3.3 V |
| **Nút nhấn điều khiển** | STM32 `GPIOB` | `PB0` (START), `PB1` (STOP), `PB10` (RESET) | Nút thường hở nối GND, kéo lên nội, chống dội polling |
| **Truyền STM32 -> ESP32-S3** | `USART1` -> `UART2` | STM32 `PA9` (TX) -> ESP32-S3 `GPIO1` (RX), chung `GND` | 115200 baud, 8N1 (`PA10` <-> `GPIO2` tùy chọn) |
| **Mạch nạp ST-Link V2** | SWD | `PA13` (SWDIO), `PA14` (SWCLK), `GND` | Nạp địa chỉ `0x08000000` qua OpenOCD |

---

## Giao thức truyền dữ liệu & API

### 1. Khung truyền UART từ STM32 sang ESP32-S3 (115200 8N1)

| Khung dữ liệu | Thời điểm gửi | Ví dụ | Ý nghĩa |
| :--- | :--- | :--- | :--- |
| `P:<mmHg>\n` | Mỗi mẫu hợp lệ khi đang ở trạng thái `MEASURING` | `P:123.4\n` | Áp suất vòng bít thời gian thực (`-100.0` đến `400.0`) |
| `R:<sys>,<dia>,<pulse>\n` | Khi kết thúc chu kỳ 30 giây | `R:124,78,72\n` | Kết quả thống kê cuối chu kỳ (gửi lặp 2 lần) |

### 2. Endpoint của FastAPI Server

| Route | Xác thực | Chức năng |
| :--- | :--- | :--- |
| `GET /` | Không | Trả về giao diện Dashboard HTML5 Canvas (`server/static/index.html`) |
| `WS /ws` | Không | Đẩy dữ liệu áp suất và kết quả theo thời gian thực xuống trình duyệt |
| `GET /api/state` | Không | Lấy mẫu mới nhất, 120 mẫu gần nhất và lịch sử đo |
| `GET /api/history` | Không | Lấy tối đa 50 bản ghi lưu trong SQLite |
| `POST /api/pressure` | `X-API-Key` | Nhận gói áp suất JSON từ ESP32-S3 |
| `POST /api/result` | `X-API-Key` | Lưu gói kết quả `sys_mmhg`, `dia_mmhg`, `pulse_bpm` |
| `POST /api/tare` | Không | Hiệu chỉnh điểm 0 phần mềm theo giá trị thô hiện tại |
| `POST /api/demo/start` / `stop` | Không | Bật hoặc tắt bộ sinh sóng áp suất giả lập 29 giây |

---

## Hướng dẫn chạy nhanh

### 1. Chạy thử Web Dashboard trên máy tính (Không cần phần cứng)

```powershell
cd server
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe run.py
```

Hoặc nhấn đúp `server\start_windows.bat`. Sau đó mở `http://127.0.0.1:8000` và kích hoạt chế độ mô phỏng từ terminal khác:

```powershell
curl.exe -X POST http://127.0.0.1:8000/api/demo/start
```

### 2. Biên dịch Firmware STM32 và chạy Unit Test C

Cần cài **GNU Arm Embedded Toolchain (`arm-none-eabi-gcc`)** và **GCC** trên máy:

```powershell
# Build firmware STM32 JARVIS V10
cd firmware\stm32-jarvis
.\build_stm32.ps1

# Nạp qua ST-Link (OpenOCD)
.\BUILD_AND_FLASH_STM32.ps1
```

Chạy kiểm thử hồi quy thuật toán trên PC:

```bash
cd firmware/stm32-jarvis
gcc -std=gnu11 -Wall -Wextra -IInc Src/bp_live.c research/test_v9.c -o test_v9 && ./test_v9
```

### 3. Cấu hình & nạp ESP32-S3 Gateway

Xem hướng dẫn chi tiết cho VS Code ESP-IDF tại [firmware/esp32-gateway/README.md](firmware/esp32-gateway/README.md).

```bash
cd firmware/esp32-gateway
idf.py set-target esp32s3
idf.py menuconfig   # Nhập Wi-Fi SSID, mật khẩu, IP laptop và API token
idf.py build
idf.py -p COM5 flash monitor
```

> [!IMPORTANT]
> Không bao giờ commit file `firmware/esp32-gateway/sdkconfig` hoặc `sdkconfig.old` lên Git vì chúng chứa mật khẩu Wi-Fi và API token cục bộ. Khi chạy trong mạng LAN dùng chung, hãy đổi biến môi trường `BP_API_TOKEN` trước khi chạy `server/run.py`.

---

## Kết quả biên dịch & Kiểm thử

Đã kiểm chứng trực tiếp bằng `arm-none-eabi-gcc 10.3.1` (`-Os -Wall -Wextra`) và `gcc`:

| Thành phần | `text` (B) | `data` (B) | `bss` (B) | Dung lượng Flash | Dung lượng RAM | Trạng thái |
| :--- | ---: | ---: | ---: | ---: | ---: | :--- |
| `firmware/stm32-jarvis` | 5,868 | 20 | 18,172 | **5,888 B** (5.75 KB) | **18,192 B** (17.8 KB) | 0 cảnh báo |
| `firmware/stm32-uart-legacy` | 3,640 | 24 | 1,576 | **3,664 B** (3.58 KB) | **1,600 B** (1.56 KB) | 0 cảnh báo |
| Bộ test C `research/` (6 file) | - | - | - | Chạy trên host | Chạy trên host | **6 / 6 PASS** |
| `server/app.py` & `run.py` | - | - | - | Python 3.13 | - | Đạt kiểm tra cú pháp |

---

## Giấy phép

Phát hành theo [Giấy phép MIT](LICENSE).
