/*
 * STM32 -> UART -> ESP32 -> Wi-Fi -> FastAPI
 * Data format: P:123.4\n
 * No simulated pressure data.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdbool.h>
#include <ctype.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"

#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define UART_PORT       UART_NUM_2
#define UART_RX_PIN     GPIO_NUM_1
#define UART_TX_PIN     GPIO_NUM_2
#define UART_BAUD       115200
#define WIFI_CONNECTED  BIT0

typedef struct {
    int sys;
    int dia;
    int pulse;
} bp_result_msg_t;

static const char *TAG = "BP_MONITOR";
static EventGroupHandle_t wifi_group;
static QueueHandle_t latest_pressure_queue;
static QueueHandle_t latest_result_queue;

// ========== WIFI ==========

static void wifi_handler(
    void *arg,
    esp_event_base_t base,
    int32_t id,
    void *data)
{
    (void)arg;
    (void)data;

    if (base == WIFI_EVENT &&
        id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    }
    else if (base == WIFI_EVENT &&
             id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(
            wifi_group, WIFI_CONNECTED);
        esp_wifi_connect();
        ESP_LOGW(TAG, "WiFi reconnecting");
    }
    else if (base == IP_EVENT &&
             id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(
            wifi_group, WIFI_CONNECTED);
        ESP_LOGI(TAG, "WiFi connected");
    }
}

static void wifi_start(void)
{
    wifi_group = xEventGroupCreate();
    configASSERT(wifi_group != NULL);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(
        esp_event_loop_create_default());

    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg =
        WIFI_INIT_CONFIG_DEFAULT();

    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            WIFI_EVENT,
            ESP_EVENT_ANY_ID,
            wifi_handler,
            NULL));

    ESP_ERROR_CHECK(
        esp_event_handler_register(
            IP_EVENT,
            IP_EVENT_STA_GOT_IP,
            wifi_handler,
            NULL));

    wifi_config_t wifi_cfg = {0};

    strncpy(
        (char *)wifi_cfg.sta.ssid,
        CONFIG_BP_WIFI_SSID,
        sizeof(wifi_cfg.sta.ssid) - 1);

    strncpy(
        (char *)wifi_cfg.sta.password,
        CONFIG_BP_WIFI_PASSWORD,
        sizeof(wifi_cfg.sta.password) - 1);

    ESP_ERROR_CHECK(
        esp_wifi_set_mode(WIFI_MODE_STA));

    ESP_ERROR_CHECK(
        esp_wifi_set_config(
            WIFI_IF_STA, &wifi_cfg));

    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    ESP_LOGI(TAG, "Connecting WiFi...");
}

// ========== UART STM32 ==========

static void uart_start(void)
{
    uart_config_t cfg = {
        .baud_rate = UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(
        uart_driver_install(
            UART_PORT, 2048, 0, 0, NULL, 0));

    ESP_ERROR_CHECK(
        uart_param_config(UART_PORT, &cfg));

    ESP_ERROR_CHECK(
        uart_set_pin(
            UART_PORT,
            UART_TX_PIN,
            UART_RX_PIN,
            UART_PIN_NO_CHANGE,
            UART_PIN_NO_CHANGE));

    ESP_LOGI(TAG, "UART ready: GPIO16");
}

// Accepts: P:123.4 or PRESSURE:123.4

static bool parse_pressure(
    const char *line,
    float *pressure)
{
    const char *p = line;

    while (isspace((unsigned char)*p))
        p++;

    if (strncmp(p, "P:", 2) == 0)
        p += 2;
    else if (strncmp(
                 p, "PRESSURE:", 9) == 0)
        p += 9;
    else
        return false;

    char *end = NULL;
    float value = strtof(p, &end);

    if (end == p || !isfinite(value))
        return false;

    while (isspace((unsigned char)*end))
        end++;

    if (*end != '\0' ||
        value < -100.0f ||
        value > 400.0f)
        return false;

    *pressure = value;
    return true;
}

// Accepts: R:124,78,72 or R:124,78

static bool parse_result(
    const char *line,
    bp_result_msg_t *out)
{
    const char *p = line;
    while (isspace((unsigned char)*p))
        p++;

    if (strncmp(p, "R:", 2) == 0)
        p += 2;
    else if (strncmp(p, "BP:", 3) == 0)
        p += 3;
    else
        return false;

    int sys = 0, dia = 0, pulse = 0;
    int matched = sscanf(p, "%d,%d,%d", &sys, &dia, &pulse);
    if (matched < 2)
        return false;
    if (sys < 0 || sys > 300 || dia < 0 || dia > 300)
        return false;
    if (matched < 3 || pulse < 0 || pulse > 250)
        pulse = 0;

    out->sys = sys;
    out->dia = dia;
    out->pulse = pulse;
    return true;
}

static void uart_reader_task(void *arg)
{
    (void)arg;

    uint8_t bytes[128];
    char line[64];
    size_t pos = 0;

    while (1) {
        int n = uart_read_bytes(
            UART_PORT,
            bytes,
            sizeof(bytes),
            pdMS_TO_TICKS(10));

        for (int i = 0; i < n; i++) {
            char ch = (char)bytes[i];

            if (ch == '\n' || ch == '\r') {
                if (pos > 0) {
                    line[pos] = '\0';

                    float pressure;
                    bp_result_msg_t res;

                    if (parse_pressure(
                            line, &pressure)) {

                        xQueueOverwrite(
                            latest_pressure_queue,
                            &pressure);

                        ESP_LOGI(
                            TAG,
                            "STM32: %.2f mmHg",
                            pressure);
                    }
                    else if (parse_result(line, &res)) {
                        xQueueOverwrite(
                            latest_result_queue,
                            &res);

                        ESP_LOGI(
                            TAG,
                            "STM32 RESULT: SYS=%d DIA=%d PULSE=%d",
                            res.sys, res.dia, res.pulse);
                    }
                    else {
                        ESP_LOGW(
                            TAG,
                            "Invalid: %s", line);
                    }

                    pos = 0;
                }
            }
            else if (ch >= 32 && ch <= 126) {
                if (pos < sizeof(line) - 1)
                    line[pos++] = ch;
                else
                    pos = 0;
            }
        }
    }
}

// ========== HTTP POST (KEEP-ALIVE) ==========

static esp_http_client_handle_t http_client = NULL;

static void reset_http_client(void)
{
    if (http_client != NULL) {
        esp_http_client_cleanup(http_client);
        http_client = NULL;
    }
}

static bool ensure_http_client(void)
{
    if (http_client != NULL)
        return true;

    esp_http_client_config_t cfg = {
        .url = CONFIG_BP_SERVER_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 1200,
        .keep_alive_enable = true,
        .keep_alive_idle = 10,
        .keep_alive_interval = 5,
        .keep_alive_count = 3,
    };

    http_client = esp_http_client_init(&cfg);
    if (http_client == NULL) {
        ESP_LOGE(TAG, "HTTP init failed");
        return false;
    }

    esp_http_client_set_header(
        http_client,
        "Content-Type",
        "application/json");

    esp_http_client_set_header(
        http_client,
        "X-API-Key",
        CONFIG_BP_API_TOKEN);

    esp_http_client_set_header(
        http_client,
        "Connection",
        "keep-alive");

    return true;
}

static void post_pressure(float pressure)
{
    if (!ensure_http_client())
        return;

    char json[256];

    int64_t uptime_ms =
        esp_timer_get_time() / 1000;

    snprintf(
        json,
        sizeof(json),
        "{\"device_id\":\"%s\","
        "\"t_ms\":%" PRId64 ","
        "\"pressure_mmhg\":%.2f,"
        "\"demo\":false}",
        CONFIG_BP_DEVICE_ID,
        uptime_ms,
        pressure);

    esp_http_client_set_post_field(
        http_client,
        json,
        strlen(json));

    esp_err_t err =
        esp_http_client_perform(http_client);

    if (err == ESP_OK) {
        int status =
            esp_http_client_get_status_code(
                http_client);

        if (status >= 200 && status < 300) {
            ESP_LOGI(
                TAG,
                "POST %d: %.2f mmHg",
                status,
                pressure);
        }
        else {
            ESP_LOGW(
                TAG,
                "HTTP status: %d", status);
            reset_http_client();
        }
    }
    else {
        ESP_LOGW(
            TAG,
            "POST failed: %s",
            esp_err_to_name(err));
        reset_http_client();
    }
}

static void build_result_url(char *out, size_t out_size)
{
    const char *base = CONFIG_BP_SERVER_URL;
    const char *pos = strstr(base, "/api/pressure");
    if (pos != NULL) {
        size_t prefix_len = (size_t)(pos - base);
        snprintf(out, out_size, "%.*s/api/result", (int)prefix_len, base);
    } else {
        snprintf(out, out_size, "%s", base);
    }
}

static void post_result(const bp_result_msg_t *res)
{
    char url[256];
    char json[256];
    build_result_url(url, sizeof(url));

    snprintf(
        json,
        sizeof(json),
        "{\"device_id\":\"%s\","
        "\"sys_mmhg\":%d,"
        "\"dia_mmhg\":%d,"
        "\"pulse_bpm\":%d,"
        "\"demo\":false}",
        CONFIG_BP_DEVICE_ID,
        res->sys,
        res->dia,
        res->pulse);

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 2000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        ESP_LOGE(TAG, "Result HTTP init failed");
        return;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "X-API-Key", CONFIG_BP_API_TOKEN);
    esp_http_client_set_post_field(client, json, strlen(json));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        ESP_LOGI(TAG, "RESULT POST %d: SYS=%d DIA=%d PULSE=%d",
                 status, res->sys, res->dia, res->pulse);
    } else {
        ESP_LOGW(TAG, "RESULT POST failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

// ========== SEND TASK ==========

static void sender_task(void *arg)
{
    (void)arg;
    float pressure;
    bp_result_msg_t res;

    while (1) {
        if (xQueueReceive(latest_result_queue, &res, 0) == pdTRUE) {
            if (xEventGroupGetBits(wifi_group) & WIFI_CONNECTED) {
                post_result(&res);
            } else {
                ESP_LOGW(TAG, "WiFi unavailable for result");
            }
            continue;
        }

        if (xQueueReceive(
                latest_pressure_queue,
                &pressure,
                pdMS_TO_TICKS(50)) == pdTRUE) {

            if (xEventGroupGetBits(
                    wifi_group) &
                WIFI_CONNECTED) {

                post_pressure(pressure);
            }
            else {
                ESP_LOGW(
                    TAG,
                    "WiFi unavailable");
            }
        }
    }
}

// ========== MAIN ==========

void app_main(void)
{
    esp_err_t err = nvs_flash_init();

    if (err == ESP_ERR_NVS_NO_FREE_PAGES ||
        err == ESP_ERR_NVS_NEW_VERSION_FOUND) {

        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }

    ESP_ERROR_CHECK(err);

    latest_pressure_queue =
        xQueueCreate(1, sizeof(float));

    latest_result_queue =
        xQueueCreate(1, sizeof(bp_result_msg_t));

    configASSERT(
        latest_pressure_queue != NULL &&
        latest_result_queue != NULL);

    uart_start();
    wifi_start();

    xTaskCreate(
        uart_reader_task,
        "stm32_uart",
        4096,
        NULL,
        10,
        NULL);

    xTaskCreate(
        sender_task,
        "send_http",
        6144,
        NULL,
        5,
        NULL);
}