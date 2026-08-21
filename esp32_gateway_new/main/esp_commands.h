/**
 * @file esp_commands.h
 * @brief ESP32专属命令处理
 * @details 处理WiFi配置、系统控制等ESP32特定命令
 */

#ifndef ESP_COMMANDS_H
#define ESP_COMMANDS_H

#include <stdbool.h>
#include <stddef.h>

/**
 * @brief 初始化命令处理模块
 */
void esp_commands_init(void);

/**
 * @brief 处理接收到的命令
 * @param cmd 命令字符串（以\n结尾）
 * @param response_buf 响应缓冲区
 * @param buf_size 缓冲区大小
 * @return true表示命令已处理（ESP32专属），false表示需要转发给STM32
 */
bool esp_commands_handle(const char *cmd, char *response_buf, size_t buf_size);

/**
 * @brief 处理挂起的操作（重启、恢复出厂等）
 * @note 应在响应发送后调用，确保客户端收到响应
 */
void esp_commands_process_pending(void);

#endif // ESP_COMMANDS_H

