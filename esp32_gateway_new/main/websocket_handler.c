/**
 * @file websocket_handler.c
 * @brief WebSocket处理器实现 - 实时日志推送 (简化版本)
 */

#include "esp_err.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "websocket_handler.h"
#include <string.h>
#include <sys/time.h>

// 检查 WebSocket 支持
#ifndef HTTPD_WS_TYPE_TEXT
// WebSocket 不支持，使用降级方案
#define WEBSOCKET_DISABLED 1
#endif

static const char *TAG = "WEBSOCKET";

#ifdef WEBSOCKET_DISABLED
// WebSocket 不支持时的空实现
esp_err_t websocket_handler_init(httpd_handle_t server) {
    ESP_LOGW(TAG, "WebSocket not supported in this ESP-IDF version, using fallback");
    (void)server;
    return ESP_OK; // 返回成功，但不实际初始化
}

void websocket_send_log(const char *level, const char *message, const char *source) {
    // 空实现 - WebSocket 不支持时不做任何事
    (void)level;
    (void)message;
    (void)source;
}

void websocket_broadcast(const char *type, const char *data) {
    // 空实现
    (void)type;
    (void)data;
}

int websocket_get_connection_count(void) {
    return 0;
}
#else
// 正常的 WebSocket 实现

// 简化的WebSocket连接管理
#define MAX_WEBSOCKET_CONNECTIONS 2
static httpd_handle_t s_websocket_server = NULL;
static int s_websocket_fds[MAX_WEBSOCKET_CONNECTIONS];
static int s_connection_count = 0;

/**
 * @brief 获取当前时间戳字符串
 * @param buffer 时间戳缓冲区
 * @param size 缓冲区大小
 */
static void get_timestamp(char *buffer, size_t size) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    struct tm timeinfo;
    localtime_r(&tv.tv_sec, &timeinfo);

    snprintf(buffer, size, "%02d:%02d:%02d.%03ld",
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec,
             tv.tv_usec / 1000);
}

/**
 * @brief 添加WebSocket连接 (简化版本)
 * @param fd 文件描述符
 */
static void websocket_add_connection(int fd) {
    if (s_connection_count < MAX_WEBSOCKET_CONNECTIONS) {
        s_websocket_fds[s_connection_count++] = fd;
        ESP_LOGI(TAG, "WebSocket client connected (total: %d)", s_connection_count);
    } else {
        ESP_LOGW(TAG, "WebSocket connection limit reached (%d)", MAX_WEBSOCKET_CONNECTIONS);
    }
}

/**
 * @brief 移除WebSocket连接 (简化版本)
 * @param fd 文件描述符
 */
static void __attribute__((unused)) websocket_remove_connection(int fd) {
    for (int i = 0; i < s_connection_count; i++) {
        if (s_websocket_fds[i] == fd) {
            // 移动后面的连接向前
            for (int j = i; j < s_connection_count - 1; j++) {
                s_websocket_fds[j] = s_websocket_fds[j + 1];
            }
            s_connection_count--;
            ESP_LOGI(TAG, "WebSocket client disconnected (total: %d)", s_connection_count);
            break;
        }
    }
}

/**
 * @brief WebSocket处理函数 (简化版本)
 */
static esp_err_t websocket_handler(httpd_req_t *req) {
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "WebSocket handshake request");
        return ESP_OK;
    }

    // 简单的消息处理
    httpd_ws_frame_t ws_pkt;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WebSocket receive failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // 处理连接消息
    if (ws_pkt.type == HTTPD_WS_TYPE_TEXT && ws_pkt.len > 0) {
        char buf[16];
        size_t len = ws_pkt.len < sizeof(buf) ? ws_pkt.len : sizeof(buf) - 1;
        ws_pkt.payload = (uint8_t *)buf;
        ret = httpd_ws_recv_frame(req, &ws_pkt, len);
        if (ret == ESP_OK) {
            buf[len] = '\0';

            // 如果是连接消息，添加到连接列表
            if (strcmp(buf, "CONNECT") == 0) {
                websocket_add_connection(httpd_req_to_sockfd(req));
            }
        }
    }

    return ESP_OK;
}

/**
 * @brief 发送消息到指定WebSocket连接 (简化版本)
 * @param fd 文件描述符
 * @param message 消息内容
 * @return esp_err_t
 */
static esp_err_t websocket_send_to_fd(int fd, const char *message) {
    if (!message || !s_websocket_server) {
        return ESP_ERR_INVALID_ARG;
    }

    httpd_ws_frame_t ws_pkt;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.payload = (uint8_t *)message;
    ws_pkt.len = strlen(message);
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    return httpd_ws_send_frame_async(s_websocket_server, fd, &ws_pkt);
}

/**
 * @brief 广播消息到所有WebSocket客户端 (简化版本)
 * @param message 消息内容
 */
static void websocket_broadcast_message(const char *message) {
    if (!message) return;

    for (int i = 0; i < s_connection_count; i++) {
        esp_err_t ret = websocket_send_to_fd(s_websocket_fds[i], message);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send to WebSocket fd %d: %s",
                     s_websocket_fds[i], esp_err_to_name(ret));
        }
    }
}

/**
 * @brief 初始化WebSocket处理器
 */
esp_err_t websocket_handler_init(httpd_handle_t server) {
    if (!server) {
        ESP_LOGE(TAG, "Invalid server handle");
        return ESP_ERR_INVALID_ARG;
    }

    s_websocket_server = server;

    // 初始化连接数组（简化版本，无信号量）
    memset(s_websocket_fds, 0, sizeof(s_websocket_fds));
    s_connection_count = 0;

    // 注册WebSocket处理器
    httpd_uri_t ws_uri = {
        .uri       = "/ws",
        .method    = HTTP_GET,
        .handler   = websocket_handler,
        .user_ctx  = NULL,
    };

    esp_err_t ret = httpd_register_uri_handler(server, &ws_uri);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register WebSocket handler: %s", esp_err_to_name(ret));
        return ret;
    }

    // 注册WebSocket URI处理器
    // 注意：ESP-IDF版本可能不支持事件回调，改用简单的处理器

    ESP_LOGI(TAG, "WebSocket handler initialized successfully");
    return ESP_OK;
}

/**
 * @brief 发送日志消息到所有连接的WebSocket客户端
 */
void websocket_send_log(const char *level, const char *message, const char *source) {
    if (!level || !message || !source) return;

    char timestamp[32];
    get_timestamp(timestamp, sizeof(timestamp));

    // 简化JSON格式，避免依赖cJSON
    char json_buffer[256];
    snprintf(json_buffer, sizeof(json_buffer),
             "{\"type\":\"log\",\"level\":\"%s\",\"source\":\"%s\",\"timestamp\":\"%s\",\"message\":\"%s\"}",
             level, source, timestamp, message);

    websocket_broadcast_message(json_buffer);
}

/**
 * @brief 广播自定义消息到所有WebSocket客户端
 */
void websocket_broadcast(const char *type, const char *data) {
    if (!type || !data) return;

    // 简化JSON格式
    char json_buffer[128];
    snprintf(json_buffer, sizeof(json_buffer),
             "{\"type\":\"%s\",\"data\":\"%s\"}",
             type, data);

    websocket_broadcast_message(json_buffer);
}

/**
 * @brief 获取当前WebSocket连接数量
 */
int websocket_get_connection_count(void) {
    return s_connection_count;
}

#endif // WEBSOCKET_DISABLED
