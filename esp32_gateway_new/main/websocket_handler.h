/**
 * @file websocket_handler.h
 * @brief WebSocket处理器头文件
 */

#ifndef WEBSOCKET_HANDLER_H
#define WEBSOCKET_HANDLER_H

#include "esp_err.h"        // For esp_err_t
#include "esp_http_server.h" // For httpd_handle_t, httpd_ws_frame_t, etc.

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief WebSocket日志消息结构体
 */
typedef struct {
    char level[16];     // 日志级别: "INFO", "ERROR", "WARNING", "SUCCESS", "CRITICAL"
    char timestamp[32]; // 时间戳
    char message[256];  // 日志消息
    char source[16];    // 来源: "ESP32", "STM32"
} websocket_log_message_t;

/**
 * @brief 初始化WebSocket处理器
 * @param server HTTP服务器句柄
 * @return esp_err_t
 */
esp_err_t websocket_handler_init(httpd_handle_t server);

/**
 * @brief 发送日志消息到所有连接的WebSocket客户端
 * @param level 日志级别
 * @param message 日志消息
 * @param source 来源 ("ESP32" 或 "STM32")
 */
void websocket_send_log(const char *level, const char *message, const char *source);

/**
 * @brief 广播自定义消息到所有WebSocket客户端
 * @param type 消息类型
 * @param data JSON格式的数据
 */
void websocket_broadcast(const char *type, const char *data);

/**
 * @brief 获取当前WebSocket连接数量
 * @return 连接数量
 */
int websocket_get_connection_count(void);

#ifdef __cplusplus
}
#endif

#endif /* WEBSOCKET_HANDLER_H */
