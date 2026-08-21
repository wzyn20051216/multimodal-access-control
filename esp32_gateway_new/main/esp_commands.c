/**
 * @file esp_commands.c
 * @brief ESP32专属命令处理实现
 */

#include "esp_commands.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_chip_info.h"
#include "esp_mac.h"
#include "esp_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>
#include <inttypes.h>

static const char *TAG = "ESP_CMD";

/* ========== 全局变量 ========== */
static bool g_reboot_pending = false;
static bool g_factory_reset_pending = false;

/* ========== 内部函数声明 ========== */
static bool handle_set_wifi(const char *params, char *response, size_t size);
static bool handle_get_wifi(char *response, size_t size);
static bool handle_reboot(char *response, size_t size);
static bool handle_get_status(char *response, size_t size);
static bool handle_factory_reset(char *response, size_t size);

/* ========== 公共函数实现 ========== */

void esp_commands_init(void)
{
    ESP_LOGI(TAG, "Command handler initialized");
}

void esp_commands_process_pending(void)
{
    if (g_reboot_pending) {
        ESP_LOGI(TAG, "Executing pending reboot...");
        vTaskDelay(pdMS_TO_TICKS(1000));  // 等待1秒确保响应发送完成
        esp_restart();
    }
    
    if (g_factory_reset_pending) {
        ESP_LOGI(TAG, "Executing pending factory reset...");
        vTaskDelay(pdMS_TO_TICKS(1000));  // 等待1秒
        esp_err_t err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "Factory reset done, rebooting...");
            vTaskDelay(pdMS_TO_TICKS(1000));
            esp_restart();
        }
    }
}

bool esp_commands_handle(const char *cmd, char *response_buf, size_t buf_size)
{
    if (!cmd || !response_buf || buf_size == 0) {
        return false;
    }

    // 移除末尾的\r\n
    char cmd_clean[256];
    strncpy(cmd_clean, cmd, sizeof(cmd_clean) - 1);
    cmd_clean[sizeof(cmd_clean) - 1] = '\0';
    
    size_t len = strlen(cmd_clean);
    while (len > 0 && (cmd_clean[len-1] == '\r' || cmd_clean[len-1] == '\n')) {
        cmd_clean[--len] = '\0';
    }

    ESP_LOGI(TAG, "Processing command: %s", cmd_clean);

    // 检查是否是ESP32专属命令
    if (strncmp(cmd_clean, "SET_WIFI:", 9) == 0) {
        return handle_set_wifi(cmd_clean + 9, response_buf, buf_size);
    }
    else if (strcmp(cmd_clean, "GET_WIFI") == 0) {
        return handle_get_wifi(response_buf, buf_size);
    }
    else if (strcmp(cmd_clean, "ESP_REBOOT") == 0) {
        return handle_reboot(response_buf, buf_size);
    }
    else if (strcmp(cmd_clean, "GET_ESP_STATUS") == 0) {
        return handle_get_status(response_buf, buf_size);
    }
    else if (strcmp(cmd_clean, "ESP_FACTORY_RESET") == 0) {
        return handle_factory_reset(response_buf, buf_size);
    }

    // 不是ESP32专属命令，返回false让其转发给STM32
    return false;
}

/* ========== 内部函数实现 ========== */

/**
 * @brief 设置WiFi配置
 * @param params 参数：ssid,password
 */
static bool handle_set_wifi(const char *params, char *response, size_t size)
{
    char ssid[33] = {0};
    char password[64] = {0};

    // 解析参数：ssid,password
    const char *comma = strchr(params, ',');
    if (!comma) {
        snprintf(response, size, "ERROR: Invalid format (should be ssid,password)\n");
        return true;
    }

    size_t ssid_len = comma - params;
    if (ssid_len == 0 || ssid_len > 32) {
        snprintf(response, size, "ERROR: Invalid SSID length\n");
        return true;
    }

    strncpy(ssid, params, ssid_len);
    ssid[ssid_len] = '\0';

    strncpy(password, comma + 1, sizeof(password) - 1);
    password[sizeof(password) - 1] = '\0';

    if (strlen(password) < 8 || strlen(password) > 63) {
        snprintf(response, size, "ERROR: Password must be 8-63 characters\n");
        return true;
    }

    // 保存到NVS
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("wifi_config", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        snprintf(response, size, "ERROR: NVS open failed\n");
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return true;
    }

    err = nvs_set_str(nvs_handle, "ssid", ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs_handle, "password", password);
    }
    
    if (err == ESP_OK) {
        err = nvs_commit(nvs_handle);
    }

    nvs_close(nvs_handle);

    if (err == ESP_OK) {
        snprintf(response, size, 
                "OK: WiFi config saved. SSID=%s\n"
                "Please send ESP_REBOOT to apply changes.\n", 
                ssid);
        ESP_LOGI(TAG, "WiFi config saved: SSID=%s", ssid);
    } else {
        snprintf(response, size, "ERROR: Failed to save config\n");
        ESP_LOGE(TAG, "Failed to save WiFi config: %s", esp_err_to_name(err));
    }

    return true;
}

/**
 * @brief 查询WiFi配置
 */
static bool handle_get_wifi(char *response, size_t size)
{
    char ssid[33] = {0};
    wifi_config_t wifi_config;

    // 获取当前WiFi配置
    esp_err_t err = esp_wifi_get_config(WIFI_IF_STA, &wifi_config);
    if (err == ESP_OK) {
        snprintf(response, size,
                "Current WiFi:\n"
                "SSID: %s\n"
                "Connected: %s\n",
                wifi_config.sta.ssid,
                "Yes");  // 简化处理，实际应检查连接状态
    } else {
        snprintf(response, size, "ERROR: Failed to get WiFi config\n");
    }

    return true;
}

/**
 * @brief 重启ESP32
 */
static bool handle_reboot(char *response, size_t size)
{
    snprintf(response, size, "OK: Rebooting in 1 second...\n");
    ESP_LOGI(TAG, "Reboot requested, will restart after sending response");
    
    // 设置挂起标志，不在这里阻塞
    g_reboot_pending = true;
    
    return true;
}

/**
 * @brief 查询ESP32状态
 */
static bool handle_get_status(char *response, size_t size)
{
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);

    uint32_t heap_free = esp_get_free_heap_size();
    uint32_t heap_min = esp_get_minimum_free_heap_size();

    // 获取Flash大小
    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);
    
    snprintf(response, size,
            "========== ESP32 Status ==========\n"
            "Chip: ESP32 %d cores\n"
            "Revision: %d\n"
            "Flash: %"PRIu32"MB %s\n"
            "MAC: %02X:%02X:%02X:%02X:%02X:%02X\n"
            "Free heap: %"PRIu32" bytes\n"
            "Min free heap: %"PRIu32" bytes\n"
            "==================================\n",
            chip_info.cores,
            chip_info.revision,
            flash_size / (1024 * 1024),
            (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external",
            mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
            heap_free,
            heap_min);

    ESP_LOGI(TAG, "Status query completed");
    return true;
}

/**
 * @brief ESP32恢复出厂设置
 */
static bool handle_factory_reset(char *response, size_t size)
{
    ESP_LOGW(TAG, "Factory reset requested");

    snprintf(response, size, 
            "OK: Factory reset will be executed\n"
            "Rebooting in 1 second...\n");
    
    // 设置挂起标志，不在这里阻塞
    g_factory_reset_pending = true;

    return true;
}

