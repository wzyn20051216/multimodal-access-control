/**
 * @file web_server.h
 * @brief ESP32 Web服务器模块
 * @details 提供Web界面用于配置、监控和控制
 */

#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <esp_http_server.h>

/**
 * @brief 初始化Web服务器
 * @return httpd_handle_t 返回Web服务器句柄，失败返回NULL
 */
httpd_handle_t start_web_server(void);

/**
 * @brief 停止Web服务器
 * @param server Web服务器句柄
 */
void stop_web_server(httpd_handle_t server);

#endif // WEB_SERVER_H
