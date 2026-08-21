/**
 * @file    main.c
 * @brief   ESP32-S3 WiFi网关 - 智能门禁系统
 * @version v1.2
 * @date    2025-11-08
 * 
 * @功能说明
 * 1. WiFi Station模式连接网络
 * 2. TCP服务器（端口8080），接收上位机连接
 * 3. UART与STM32通信（115200bps）
 * 4. 双向数据透传：UART ↔ TCP
 * 
 * @硬件连接
 * STM32 UART2          ESP32 UART1
 * PA2 (TX) ────────→ GPIO16 (RX)
 * PA3 (RX) ←──────── GPIO17 (TX)
 * GND      ←───────→ GND
 * 
 * @性能指标
 * - 转发延迟：<100ms
 * - 缓冲区：2048字节
 * - 最大连接：1个客户端
 */

#include <string.h>
#include <errno.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_task_wdt.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "lwip/sockets.h"
#include "esp_commands.h"
#include "web_server.h"
#include "websocket_handler.h"

/* ========== 配置参数 ========== */

// WiFi配置（默认值，可通过NVS覆盖）
#define WIFI_SSID_DEFAULT      "iPhone"        // WiFi名称（默认）
#define WIFI_PASSWORD_DEFAULT  "12345678"      // WiFi密码（默认）
#define WIFI_SSID_MAX_LEN      32
#define WIFI_PASSWORD_MAX_LEN  64

// TCP服务器配置
#define TCP_PORT       8080            // 监听端口

// UART配置（与STM32通信）
#define UART_NUM       UART_NUM_1      // UART编号
#define UART_TX_PIN    GPIO_NUM_17     // TX引脚 → STM32 RX
#define UART_RX_PIN    GPIO_NUM_16     // RX引脚 ← STM32 TX
#define UART_BAUD      115200          // 波特率
#define UART_BUF_SIZE  2048            // 缓冲区大小

// LED指示灯
#define LED_GPIO       GPIO_NUM_2      // 状态LED

/* ========== 全局变量 ========== */

static const char *TAG = "GATEWAY";

// WiFi事件组
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0

// TCP客户端socket（-1表示无连接）
static int s_client_sock = -1;

// Web服务器句柄
static httpd_handle_t s_web_server = NULL;

// WiFi配置（从NVS加载或使用默认值）
static char s_wifi_ssid[WIFI_SSID_MAX_LEN] = WIFI_SSID_DEFAULT;
static char s_wifi_password[WIFI_PASSWORD_MAX_LEN] = WIFI_PASSWORD_DEFAULT;

/* ========== 配置管理功能 ========== */

/**
 * @brief 从NVS加载WiFi配置
 * @return true加载成功，false使用默认值
 */
static bool config_load_wifi(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("config", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "NVS not found, using default WiFi config");
        return false;
    }
    
    size_t ssid_len = sizeof(s_wifi_ssid);
    size_t pass_len = sizeof(s_wifi_password);
    
    bool loaded = false;
    
    // 读取SSID
    err = nvs_get_str(nvs_handle, "wifi_ssid", s_wifi_ssid, &ssid_len);
    if (err == ESP_OK) {
        // 读取密码
        err = nvs_get_str(nvs_handle, "wifi_pass", s_wifi_password, &pass_len);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Loaded WiFi config from NVS: %s", s_wifi_ssid);
            loaded = true;
        }
    }
    
    nvs_close(nvs_handle);
    
    if (!loaded) {
        ESP_LOGI(TAG, "Using default WiFi config: %s", WIFI_SSID_DEFAULT);
    }
    
    return loaded;
}

/**
 * @brief 保存WiFi配置到NVS
 * @param ssid WiFi名称
 * @param password WiFi密码
 * @return ESP_OK成功，其他失败
 */
static esp_err_t config_save_wifi(const char* ssid, const char* password)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("config", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS");
        return err;
    }
    
    // 保存SSID
    err = nvs_set_str(nvs_handle, "wifi_ssid", ssid);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return err;
    }
    
    // 保存密码
    err = nvs_set_str(nvs_handle, "wifi_pass", password);
    if (err != ESP_OK) {
        nvs_close(nvs_handle);
        return err;
    }
    
    // 提交
    err = nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
    
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "WiFi config saved to NVS");
        strncpy(s_wifi_ssid, ssid, sizeof(s_wifi_ssid) - 1);
        strncpy(s_wifi_password, password, sizeof(s_wifi_password) - 1);
    }
    
    return err;
}

/* ========== WiFi功能 ========== */

/**
 * @brief WiFi事件处理函数
 * @param arg 用户参数（未使用）
 * @param event_base 事件基类（WIFI_EVENT或IP_EVENT）
 * @param event_id 事件ID
 * @param event_data 事件数据
 */
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        esp_wifi_connect();
        ESP_LOGI(TAG, "Reconnecting to WiFi...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "WiFi connected, IP: " IPSTR, IP2STR(&event->ip_info.ip));
        websocket_send_log("SUCCESS", "WiFi已连接", "ESP32");
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

/**
 * @brief 初始化WiFi并连接
 */
static void wifi_init(void)
{
    // 尝试从NVS加载WiFi配置
    config_load_wifi();
    
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    // 使用加载的WiFi配置
    wifi_config_t wifi_config = {0};
    memcpy(wifi_config.sta.ssid, s_wifi_ssid, strlen(s_wifi_ssid) + 1);
    memcpy(wifi_config.sta.password, s_wifi_password, strlen(s_wifi_password) + 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi connecting to: %s", s_wifi_ssid);

    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group, 
                                           WIFI_CONNECTED_BIT, 
                                           pdFALSE, pdFALSE, 
                                           pdMS_TO_TICKS(30000));
    
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "WiFi connected successfully");
    } else {
        ESP_LOGW(TAG, "WiFi connection timeout, will retry in background");
    }
}

/* ========== UART功能 ========== */

/**
 * @brief 初始化UART（与STM32通信）
 */
static void uart_init(void)
{
    uart_config_t uart_config = {
        .baud_rate = UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
    };
    
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM, UART_BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM, UART_TX_PIN, UART_RX_PIN, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    
    ESP_LOGI(TAG, "UART initialized (baudrate: %d, RX: GPIO%d, TX: GPIO%d)", 
             UART_BAUD, UART_RX_PIN, UART_TX_PIN);
}

/* ========== LED功能 ========== */

/**
 * @brief 初始化LED状态指示灯
 */
static void led_init(void)
{
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
    gpio_set_level(LED_GPIO, 0);
}

/* ========== TCP服务器 ========== */

/**
 * @brief TCP服务器任务
 * @功能 监听8080端口，接受客户端连接，转发TCP数据到UART
 * @param pvParameters 任务参数（未使用）
 */
static void tcp_server_task(void *pvParameters)
{
    int listen_sock = -1;
    char rx_buffer[256];

    while (1) {
        if (listen_sock < 0) {
            struct sockaddr_in dest_addr = {
                .sin_addr.s_addr = htonl(INADDR_ANY),
                .sin_family = AF_INET,
                .sin_port = htons(TCP_PORT)
            };

            listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
            if (listen_sock < 0) {
                ESP_LOGE(TAG, "Socket creation failed");
                vTaskDelay(pdMS_TO_TICKS(2000));
                continue;
            }

            int opt = 1;
            setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

            if (bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr)) != 0) {
                ESP_LOGE(TAG, "Bind failed");
                close(listen_sock);
                listen_sock = -1;
                vTaskDelay(pdMS_TO_TICKS(2000));
                continue;
            }

            if (listen(listen_sock, 1) != 0) {
                ESP_LOGE(TAG, "Listen failed");
                close(listen_sock);
                listen_sock = -1;
                vTaskDelay(pdMS_TO_TICKS(2000));
                continue;
            }

            ESP_LOGI(TAG, "TCP server started on port: %d", TCP_PORT);
        }

        ESP_LOGI(TAG, "Waiting for client connection...");

        struct sockaddr_in source_addr;
        socklen_t addr_len = sizeof(source_addr);
        
        // 设置accept超时为60秒
        struct timeval timeout = { .tv_sec = 60, .tv_usec = 0 };
        setsockopt(listen_sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

        int client_sock = accept(listen_sock, (struct sockaddr *)&source_addr, &addr_len);
        if (client_sock < 0) {
            continue;  // 超时或错误，继续等待
        }

        char addr_str[32];
        inet_ntoa_r(source_addr.sin_addr, addr_str, sizeof(addr_str));
        ESP_LOGI(TAG, "Client connected: %s", addr_str);
        char client_msg[64];
        snprintf(client_msg, sizeof(client_msg), "客户端连接: %s", addr_str);
        websocket_send_log("INFO", client_msg, "ESP32");

        s_client_sock = client_sock;
        
        // 设置recv超时为1秒
        struct timeval recv_timeout = { .tv_sec = 1, .tv_usec = 0 };
        setsockopt(client_sock, SOL_SOCKET, SO_RCVTIMEO, &recv_timeout, sizeof(recv_timeout));

        while (s_client_sock == client_sock) {
            int len = recv(client_sock, rx_buffer, sizeof(rx_buffer), 0);
            
            if (len > 0) {
                // 接收到数据，先检查是否是ESP32专属命令
                rx_buffer[len < sizeof(rx_buffer) ? len : sizeof(rx_buffer) - 1] = '\0';
                
                char response_buf[512];
                if (esp_commands_handle((char *)rx_buffer, response_buf, sizeof(response_buf))) {
                    // 是ESP32专属命令，已处理完成
                    ESP_LOGI(TAG, "ESP command handled");
                    
                    // 发送响应给TCP客户端
                    if (strlen(response_buf) > 0) {
                        send(s_client_sock, response_buf, strlen(response_buf), 0);
                    }
                    
                    // 处理挂起的操作（如重启、恢复出厂）
                    esp_commands_process_pending();
                } else {
                    // 不是ESP32专属命令，转发到UART（给STM32）
                    ESP_LOGI(TAG, "TCP→UART: %d bytes", len);
                    
                    int written = uart_write_bytes(UART_NUM, rx_buffer, len);
                    if (written < len) {
                        ESP_LOGW(TAG, "UART write incomplete: %d/%d", written, len);
                    }
                }
            } else if (len == 0) {
                // 客户端正常断开
                ESP_LOGI(TAG, "Client disconnected");
                break;
            } else {
                // 接收错误或超时
                if (errno == EAGAIN || errno == EWOULDBLOCK) {
                    // 超时，继续等待
                    continue;
                } else {
                    // 真正的错误
                    ESP_LOGE(TAG, "recv error: errno=%d", errno);
                    break;
                }
            }
        }

        // 关闭客户端连接
        shutdown(s_client_sock, SHUT_RDWR);
        close(s_client_sock);
        s_client_sock = -1;
        ESP_LOGI(TAG, "Connection closed, waiting for next client...");
    }
}

/**
 * @brief UART接收任务
 * @功能 从UART读取STM32数据，转发到TCP客户端
 * @param pvParameters 任务参数（未使用）
 */
static void uart_rx_task(void *pvParameters)
{
    uint8_t data[UART_BUF_SIZE + 1];  // +1 for null terminator

    while (1) {
        int len = uart_read_bytes(UART_NUM, data, UART_BUF_SIZE, 50 / portTICK_PERIOD_MS);
        if (len > 0) {
            // 安全终止字符串（用于显示）
            data[len] = '\0';
            
            // 只显示小于256字节的数据（避免刷屏）
            if (len < 256) {
                ESP_LOGI(TAG, "UART RX (%d bytes): %s", len, data);
                char uart_msg[128];
                snprintf(uart_msg, sizeof(uart_msg), "UART接收 (%d字节): %s", len, data);
                websocket_send_log("INFO", uart_msg, "STM32");
            } else {
                // 大数据只显示前100字节
                char preview[101];
                memcpy(preview, data, 100);
                preview[100] = '\0';
                ESP_LOGI(TAG, "UART RX (%d bytes): %.100s...", len, preview);
                char uart_msg[128];
                snprintf(uart_msg, sizeof(uart_msg), "UART接收 (%d字节): %.50s...", len, preview);
                websocket_send_log("INFO", uart_msg, "STM32");
            }
            
            if (s_client_sock >= 0) {
                // 转发到TCP客户端
                int sent = send(s_client_sock, data, len, 0);
                if (sent < 0) {
                    ESP_LOGW(TAG, "TCP send failed");
                    shutdown(s_client_sock, SHUT_RDWR);
                    close(s_client_sock);
                    s_client_sock = -1;
                } else {
                    ESP_LOGI(TAG, "UART→TCP: %d bytes", sent);
                }
            } else {
                // 无客户端连接，数据丢弃
                ESP_LOGD(TAG, "No client, dropped %d bytes", len);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/**
 * @brief LED闪烁任务
 * @功能 无客户端时快闪，有客户端时慢闪
 * @param pvParameters 任务参数（未使用）
 */
static void led_task(void *pvParameters)
{
    bool state = false;
    while (1) {
        state = !state;
        gpio_set_level(LED_GPIO, state);
        vTaskDelay(pdMS_TO_TICKS(s_client_sock >= 0 ? 1000 : 200));
    }
}

/* ========== 主程序入口 ========== */

/**
 * @brief 应用程序主入口
 * @功能 初始化所有模块，创建FreeRTOS任务
 */
void app_main(void)
{
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "  ESP32-S3 WiFi Gateway");
    ESP_LOGI(TAG, "  ESP-IDF: %s", esp_get_idf_version());
    ESP_LOGI(TAG, "========================================");

    // Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGI(TAG, "Erasing NVS and reinitializing...");
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    // Configure watchdog
    ESP_LOGI(TAG, "Configuring watchdog...");
    esp_task_wdt_deinit();
    esp_task_wdt_config_t wdt_config = {
        .timeout_ms = 60000,
        .idle_core_mask = 0,
        .trigger_panic = true
    };
    ESP_ERROR_CHECK(esp_task_wdt_init(&wdt_config));

    // Initialize peripherals
    ESP_LOGI(TAG, "Initializing peripherals...");
    led_init();
    uart_init();
    esp_commands_init();  // Initialize command handler
    
    vTaskDelay(pdMS_TO_TICKS(100));
    
    wifi_init();

    // Start web server
    ESP_LOGI(TAG, "Starting web server...");
    s_web_server = start_web_server();
    if (s_web_server) {
        ESP_LOGI(TAG, "Web server started successfully");

        // Initialize WebSocket handler
        ESP_LOGI(TAG, "Initializing WebSocket handler...");
        ret = websocket_handler_init(s_web_server);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "WebSocket handler initialized successfully");
        } else {
            ESP_LOGE(TAG, "Failed to initialize WebSocket handler: %s", esp_err_to_name(ret));
            // WebSocket初始化失败，但不影响基本功能
        }
    } else {
        ESP_LOGE(TAG, "Failed to start web server");
    }

    // Create tasks
    ESP_LOGI(TAG, "Creating tasks...");
    xTaskCreate(tcp_server_task, "tcp_server", 8192, NULL, 5, NULL);
    xTaskCreate(uart_rx_task, "uart_rx", 4096, NULL, 5, NULL);
    xTaskCreate(led_task, "led", 2048, NULL, 3, NULL);

    ESP_LOGI(TAG, "System ready, waiting for connections...");
}

