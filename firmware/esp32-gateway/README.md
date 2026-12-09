# ESP32-S3 Wi-Fi Telemetry Gateway (ESP-IDF)

Pure **ESP-IDF / FreeRTOS** C firmware (no Arduino dependency) that receives ASCII cuff pressure and result frames from the STM32F103RCT6 over UART2 and forwards them to the local FastAPI server over Wi-Fi using persistent HTTP/1.1 Keep-Alive POST requests.

## Runtime Architecture

- **`uart_reader_task` (Priority 10, 4 KB stack):** Polls `UART_NUM_2` (`GPIO1` RX, `GPIO2` TX, `115200` 8N1), validates `P:<float>` / `PRESSURE:<float>` and `R:<sys>,<dia>,<pulse>` / `BP:<sys>,<dia>,<pulse>` lines, and publishes via `xQueueOverwrite` into single-element queues so the newest reading is always sent.
- **`sender_task` (Priority 5, 6 KB stack):** Waits for Wi-Fi connectivity (`WIFI_CONNECTED` event bit, `WIFI_PS_NONE`), sends JSON payloads with the `X-API-Key` header to `POST /api/pressure` (Keep-Alive connection) and `POST /api/result`.

## Build & Flash with VS Code (ESP-IDF Extension)

1. Install the official **Espressif ESP-IDF** extension in VS Code and configure your ESP-IDF toolchain.
2. Open `firmware/esp32-gateway` (the directory containing `CMakeLists.txt`).
3. Run `ESP-IDF: Set Espressif Device Target` and select **`esp32s3`** (or `esp32` if adapting `UART_RX_PIN` / `UART_TX_PIN` for a DevKit V1 board).
4. Select the serial COM port via `ESP-IDF: Select Port to Use`.
5. Open `ESP-IDF: SDK Configuration Editor` -> **BP Monitor: local web test** and set:
   - **Wi-Fi SSID & password** (2.4 GHz network shared with the laptop running `server/run.py`)
   - **FastAPI `/api/pressure` URL:** `http://<LAPTOP_LAN_IP>:8000/api/pressure` (do not use `localhost` or `127.0.0.1`)
   - **Device ID:** e.g. `BP_ESP32_01`
   - **API token:** must match the server's `BP_API_TOKEN` environment variable (default local demo value: `bp-local-demo-token`)
6. Build, flash, and monitor:

```bash
idf.py set-target esp32s3
idf.py menuconfig
idf.py build
idf.py -p COM5 flash monitor
```

Press `Ctrl+]` to exit the serial monitor.

## Security Note

`sdkconfig` and `sdkconfig.old` store your Wi-Fi credentials and API token in plaintext. Both files are listed in `.gitignore` and must never be committed.

## Troubleshooting

- **Wi-Fi does not connect:** Confirm the access point supports 2.4 GHz and verify credentials in `menuconfig`.
- **HTTP POST failed:** Ensure `server/run.py` is running, both devices are on the same LAN, and Windows Firewall allows port `8000` on Private networks.
- **HTTP 401 Unauthorized:** `CONFIG_BP_API_TOKEN` does not match `BP_API_TOKEN` on the FastAPI server.
- **COM port missing or flash timeout:** Verify USB data cable, install CP210x/CH340/USB-JTAG driver, and hold `BOOT` while starting flash if required by your board.
