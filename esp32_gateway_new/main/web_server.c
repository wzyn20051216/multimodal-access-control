/**
 * @file web_server.c
 * @brief ESP32 Web服务器实现
 */

#include "web_server.h"
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_chip_info.h"
#include "esp_mac.h"
#include "esp_flash.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>

static const char *TAG = "WEB_SERVER";

/* ========== 全局变量 ========== */
static httpd_handle_t s_web_server = NULL;

/* ========== HTML模板 ========== */

static const char *INDEX_HTML = R"html(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
    <meta name="apple-mobile-web-app-capable" content="yes">
    <meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
    <meta name="theme-color" content="#007AFF">
    <title>🗝️ 智能门禁系统</title>
    <style>
        @import url('https://fonts.googleapis.com/css2?family=SF+Pro+Display:wght@400;500;600;700&display=swap');

        * {
            margin: 0;
            padding: 0;
            box-sizing: border-box;
        }

        :root {
            --primary-color: #007AFF;
            --success-color: #34C759;
            --warning-color: #FF9500;
            --danger-color: #FF3B30;
            --background-primary: linear-gradient(135deg, #667eea 0%, #764ba2 100%);
            --background-secondary: rgba(255, 255, 255, 0.1);
            --background-tertiary: rgba(255, 255, 255, 0.05);
            --text-primary: #1D1D1F;
            --text-secondary: #86868B;
            --text-tertiary: rgba(255, 255, 255, 0.8);
            --border-radius: 16px;
            --shadow-light: 0 2px 10px rgba(0, 0, 0, 0.1);
            --shadow-medium: 0 4px 20px rgba(0, 0, 0, 0.15);
            --shadow-heavy: 0 8px 32px rgba(0, 0, 0, 0.2);
            --blur: blur(20px);
        }

        body {
            font-family: -apple-system, BlinkMacSystemFont, 'SF Pro Display', 'Helvetica Neue', sans-serif;
            background: var(--background-primary);
            min-height: 100vh;
            color: var(--text-primary);
            overflow-x: hidden;
            -webkit-font-smoothing: antialiased;
            -moz-osx-font-smoothing: grayscale;
        }

        .app-container {
            max-width: 420px;
            margin: 0 auto;
            padding: 20px;
            position: relative;
        }

        /* Header Section */
        .header {
            text-align: center;
            margin-bottom: 32px;
            position: relative;
        }

        .header-icon {
            font-size: 48px;
            margin-bottom: 16px;
            filter: drop-shadow(0 4px 12px rgba(0, 122, 255, 0.3));
            animation: float 3s ease-in-out infinite;
        }

        @keyframes float {
            0%, 100% { transform: translateY(0px); }
            50% { transform: translateY(-10px); }
        }

        .header-title {
            font-size: 28px;
            font-weight: 700;
            color: white;
            margin-bottom: 8px;
            text-shadow: 0 2px 4px rgba(0, 0, 0, 0.2);
        }

        .header-subtitle {
            font-size: 16px;
            color: var(--text-tertiary);
            font-weight: 400;
        }

        /* Status Cards */
        .status-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(140px, 1fr));
            gap: 16px;
            margin-bottom: 32px;
        }

        .status-card {
            background: var(--background-secondary);
            backdrop-filter: var(--blur);
            border-radius: var(--border-radius);
            padding: 20px;
            text-align: center;
            border: 1px solid rgba(255, 255, 255, 0.1);
            transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
            position: relative;
            overflow: hidden;
        }

        .status-card::before {
            content: '';
            position: absolute;
            top: 0;
            left: -100%;
            width: 100%;
            height: 100%;
            background: linear-gradient(90deg, transparent, rgba(255, 255, 255, 0.1), transparent);
            transition: left 0.6s;
        }

        .status-card:hover::before {
            left: 100%;
        }

        .status-card:hover {
            transform: translateY(-2px);
            box-shadow: var(--shadow-medium);
        }

        .status-icon {
            font-size: 24px;
            margin-bottom: 8px;
            display: block;
        }

        .status-value {
            font-size: 20px;
            font-weight: 600;
            color: white;
            margin-bottom: 4px;
        }

        .status-label {
            font-size: 12px;
            color: var(--text-tertiary);
            font-weight: 500;
            text-transform: uppercase;
            letter-spacing: 0.5px;
        }

        /* Control Cards */
        .control-section {
            margin-bottom: 32px;
        }

        .section-title {
            font-size: 20px;
            font-weight: 600;
            color: white;
            margin-bottom: 16px;
            display: flex;
            align-items: center;
            gap: 8px;
        }

        .control-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(160px, 1fr));
            gap: 16px;
        }

        .control-card {
            background: var(--background-secondary);
            backdrop-filter: var(--blur);
            border-radius: var(--border-radius);
            padding: 24px;
            text-align: center;
            border: 1px solid rgba(255, 255, 255, 0.1);
            transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
            cursor: pointer;
            position: relative;
            overflow: hidden;
        }

        .control-card::after {
            content: '';
            position: absolute;
            top: 50%;
            left: 50%;
            width: 0;
            height: 0;
            background: rgba(255, 255, 255, 0.1);
            border-radius: 50%;
            transform: translate(-50%, -50%);
            transition: width 0.6s, height 0.6s;
        }

        .control-card:active::after {
            width: 300px;
            height: 300px;
        }

        .control-card:hover {
            transform: translateY(-4px);
            box-shadow: var(--shadow-heavy);
            border-color: rgba(255, 255, 255, 0.2);
        }

        .control-icon {
            font-size: 32px;
            margin-bottom: 12px;
            display: block;
        }

        .control-title {
            font-size: 16px;
            font-weight: 600;
            color: white;
            margin-bottom: 4px;
        }

        .control-desc {
            font-size: 12px;
            color: var(--text-tertiary);
            font-weight: 400;
        }

        /* Settings Card */
        .settings-card {
            background: var(--background-secondary);
            backdrop-filter: var(--blur);
            border-radius: var(--border-radius);
            padding: 24px;
            border: 1px solid rgba(255, 255, 255, 0.1);
            margin-bottom: 32px;
        }

        .settings-title {
            font-size: 18px;
            font-weight: 600;
            color: white;
            margin-bottom: 20px;
            display: flex;
            align-items: center;
            gap: 8px;
        }

        .form-group {
            margin-bottom: 16px;
        }

        .form-label {
            display: block;
            font-size: 14px;
            font-weight: 500;
            color: white;
            margin-bottom: 8px;
        }

        .form-input {
            width: 100%;
            padding: 12px 16px;
            background: var(--background-tertiary);
            border: 1px solid rgba(255, 255, 255, 0.2);
            border-radius: 8px;
            color: white;
            font-size: 16px;
            transition: all 0.3s ease;
        }

        .form-input:focus {
            outline: none;
            border-color: var(--primary-color);
            box-shadow: 0 0 0 3px rgba(0, 122, 255, 0.1);
            background: rgba(255, 255, 255, 0.1);
        }

        .form-input::placeholder {
            color: var(--text-tertiary);
        }

        .settings-buttons {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 12px;
        }

        /* Logs Section */
        .logs-card {
            background: var(--background-secondary);
            backdrop-filter: var(--blur);
            border-radius: var(--border-radius);
            padding: 24px;
            border: 1px solid rgba(255, 255, 255, 0.1);
            margin-bottom: 32px;
        }

        .logs-title {
            font-size: 18px;
            font-weight: 600;
            color: white;
            margin-bottom: 16px;
            display: flex;
            align-items: center;
            gap: 8px;
        }

        .logs-container {
            background: rgba(0, 0, 0, 0.3);
            border-radius: 8px;
            padding: 16px;
            height: 200px;
            overflow-y: auto;
            font-family: 'SF Mono', 'Monaco', 'Inconsolata', 'Roboto Mono', monospace;
            font-size: 12px;
            line-height: 1.4;
            border: 1px solid rgba(255, 255, 255, 0.1);
        }

        .log-entry {
            margin-bottom: 8px;
            padding: 4px 8px;
            border-radius: 4px;
            animation: slideIn 0.3s ease-out;
        }

        @keyframes slideIn {
            from {
                opacity: 0;
                transform: translateX(-10px);
            }
            to {
                opacity: 1;
                transform: translateX(0);
            }
        }

        .log-time {
            color: #86868B;
            font-weight: 500;
        }

        .log-level {
            margin-left: 8px;
            padding: 2px 6px;
            border-radius: 3px;
            font-size: 10px;
            font-weight: 600;
            text-transform: uppercase;
        }

        .log-level-info { background: var(--primary-color); color: white; }
        .log-level-success { background: var(--success-color); color: white; }
        .log-level-warning { background: var(--warning-color); color: white; }
        .log-level-error { background: var(--danger-color); color: white; }
        .log-level-critical { background: #AF52DE; color: white; }

        .log-message {
            margin-left: 8px;
            color: #E5E5E7;
        }

        /* 实时日志特殊样式 */
        .realtime-log {
            border-left: 3px solid var(--primary-color);
            background: rgba(0, 122, 255, 0.05);
            padding-left: 12px;
            margin-bottom: 6px;
        }

        .log-source {
            margin-left: 8px;
            padding: 2px 6px;
            border-radius: 3px;
            font-size: 10px;
            font-weight: 600;
            text-transform: uppercase;
            background: rgba(255, 255, 255, 0.2);
            color: #E5E5E7;
        }

        .log-source:first-child {
            margin-left: 0;
        }

        /* Footer */
        .footer {
            text-align: center;
            padding: 20px 0;
            color: var(--text-tertiary);
            font-size: 12px;
            font-weight: 400;
        }

        .footer-icon {
            opacity: 0.6;
            margin-right: 4px;
        }

        /* Loading Animation */
        .loading {
            display: inline-block;
            width: 20px;
            height: 20px;
            border: 2px solid rgba(255, 255, 255, 0.3);
            border-radius: 50%;
            border-top-color: white;
            animation: spin 1s ease-in-out infinite;
        }

        @keyframes spin {
            to { transform: rotate(360deg); }
        }

        /* Responsive Design */
        /* Desktop Styles (Default - 769px and up) */
        @media (min-width: 769px) {
            .app-container {
                max-width: 800px;
                padding: 40px 20px;
            }

            .header {
                margin-bottom: 48px;
            }

            .header-icon {
                font-size: 56px;
            }

            .header-title {
                font-size: 36px;
                margin-bottom: 12px;
            }

            .header-subtitle {
                font-size: 18px;
            }

            .status-grid {
                grid-template-columns: repeat(4, 1fr);
                gap: 20px;
                margin-bottom: 48px;
            }

            .status-card {
                padding: 24px;
            }

            .status-icon {
                font-size: 28px;
                margin-bottom: 12px;
            }

            .status-value {
                font-size: 24px;
                margin-bottom: 6px;
            }

            .control-section {
                margin-bottom: 48px;
            }

            .section-title {
                font-size: 24px;
                margin-bottom: 20px;
            }

            .control-grid {
                grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
                gap: 20px;
            }

            .control-card {
                padding: 32px;
                cursor: pointer;
                transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
            }

            .control-icon {
                font-size: 36px;
                margin-bottom: 16px;
            }

            .control-title {
                font-size: 18px;
                margin-bottom: 6px;
            }

            .control-desc {
                font-size: 14px;
            }

            .settings-card {
                padding: 32px;
            }

            .settings-title {
                font-size: 20px;
                margin-bottom: 24px;
            }

            .form-group {
                margin-bottom: 20px;
            }

            .form-label {
                font-size: 16px;
                margin-bottom: 10px;
            }

            .form-input {
                padding: 14px 18px;
                font-size: 16px;
            }

            .settings-buttons {
                grid-template-columns: 1fr 1fr;
                gap: 16px;
                margin-top: 24px;
            }

            .logs-card {
                padding: 32px;
            }

            .logs-title {
                font-size: 20px;
                margin-bottom: 20px;
            }

            .logs-container {
                height: 300px;
                font-size: 13px;
                line-height: 1.5;
            }

            .footer {
                padding: 24px 0;
                font-size: 14px;
            }
        }

        /* Tablet Styles (481px - 768px) */
        @media (min-width: 481px) and (max-width: 768px) {
            .app-container {
                max-width: 600px;
                padding: 24px;
            }

            .status-grid {
                grid-template-columns: repeat(2, 1fr);
                gap: 16px;
            }

            .control-grid {
                grid-template-columns: repeat(2, 1fr);
                gap: 16px;
            }

            .settings-buttons {
                grid-template-columns: 1fr 1fr;
                gap: 12px;
            }

            .logs-container {
                height: 200px;
                font-size: 12px;
            }
        }

        /* Mobile Styles (480px and below) */
        @media (max-width: 480px) {
            .app-container {
                padding: 16px;
            }

            .header-title {
                font-size: 24px;
            }

            .status-grid {
                grid-template-columns: repeat(2, 1fr);
                gap: 12px;
            }

            .control-grid {
                grid-template-columns: 1fr;
                gap: 12px;
            }

            .settings-buttons {
                grid-template-columns: 1fr;
            }

            .logs-container {
                height: 150px;
                font-size: 11px;
            }
        }

        /* Desktop Mode Enhancements */
        .desktop-mode {
            /* 桌面端特有的样式优化 */
        }

        .desktop-mode .control-card {
            transition: all 0.4s cubic-bezier(0.4, 0, 0.2, 1);
        }

        .desktop-mode .status-card {
            transition: all 0.3s cubic-bezier(0.4, 0, 0.2, 1);
        }

        /* Hover Effects for Desktop */
        @media (min-width: 769px) and (hover: hover) {
            .control-card:hover {
                transform: translateY(-8px) scale(1.02);
                box-shadow: var(--shadow-heavy);
                border-color: rgba(255, 255, 255, 0.3);
            }

            .status-card:hover {
                transform: translateY(-6px) scale(1.01);
                box-shadow: var(--shadow-medium);
                border-color: rgba(255, 255, 255, 0.2);
            }

            .control-card:hover .control-icon {
                transform: scale(1.15) rotate(5deg);
                transition: all 0.3s ease;
                filter: drop-shadow(0 2px 4px rgba(0, 0, 0, 0.2));
            }

            .control-card:hover .control-title {
                color: var(--primary-color);
                transition: color 0.3s ease;
            }

            /* WiFi设置卡片悬停效果 */
            .settings-card:hover {
                border-color: rgba(255, 255, 255, 0.2);
                box-shadow: var(--shadow-medium);
            }

            /* 日志卡片悬停效果 */
            .logs-card:hover {
                border-color: rgba(255, 255, 255, 0.2);
            }

            /* 输入框聚焦增强 */
            .form-input:focus {
                transform: translateY(-1px);
                box-shadow: 0 0 0 3px rgba(0, 122, 255, 0.15),
                            0 4px 12px rgba(0, 122, 255, 0.1);
            }
        }

        /* Focus States for Accessibility */
        .control-card:focus,
        .form-input:focus,
        button:focus {
            outline: 2px solid var(--primary-color);
            outline-offset: 2px;
        }

        /* Desktop-specific Animations */
        @media (min-width: 769px) {
            .control-card:active {
                transform: translateY(-2px) scale(0.98);
                transition: all 0.1s ease;
            }

            .status-card:active {
                transform: translateY(-1px) scale(0.99);
                transition: all 0.1s ease;
            }
        }

        /* Keyboard Navigation Enhancement */
        .control-card:focus-visible,
        .status-card:focus-visible {
            outline: 3px solid var(--primary-color);
            outline-offset: 4px;
            box-shadow: 0 0 0 6px rgba(0, 122, 255, 0.1);
        }

        /* Tooltip for Desktop */
        @media (min-width: 769px) {
            .control-card {
                position: relative;
            }

            .control-card::after {
                content: attr(data-tooltip);
                position: absolute;
                bottom: 100%;
                left: 50%;
                transform: translateX(-50%);
                background: rgba(0, 0, 0, 0.8);
                color: white;
                padding: 6px 10px;
                border-radius: 4px;
                font-size: 11px;
                font-weight: 400;
                white-space: nowrap;
                max-width: none;
                text-align: center;
                opacity: 0;
                visibility: hidden;
                transition: all 0.2s ease;
                pointer-events: none;
                z-index: 1000;
            }

            .control-card:hover::after {
                opacity: 1;
                visibility: visible;
                transform: translateX(-50%) translateY(-12px);
            }

            /* 为较长tooltip设置足够宽度 */
            .control-card[data-tooltip*="查看ESP32和STM32状态"]::after,
            .control-card[data-tooltip*="重启ESP32设备"]::after,
            .control-card[data-tooltip*="恢复出厂设置"]::after {
                min-width: 200px;
                white-space: nowrap;
            }

        }

        /* High DPI Displays */
        @media (-webkit-min-device-pixel-ratio: 2), (min-resolution: 192dpi) {
            .status-icon,
            .control-icon,
            .header-icon {
                image-rendering: -webkit-optimize-contrast;
                image-rendering: crisp-edges;
            }
        }

        /* Scrollbar Styling */
        .logs-container::-webkit-scrollbar {
            width: 6px;
        }

        .logs-container::-webkit-scrollbar-track {
            background: rgba(255, 255, 255, 0.1);
            border-radius: 3px;
        }

        .logs-container::-webkit-scrollbar-thumb {
            background: rgba(255, 255, 255, 0.3);
            border-radius: 3px;
        }

        .logs-container::-webkit-scrollbar-thumb:hover {
            background: rgba(255, 255, 255, 0.5);
        }
    </style>
</head>
<body>
    <div class="app-container">
        <!-- Header -->
        <div class="header">
            <div class="header-icon">🗝️</div>
            <div class="header-title">智能门禁系统</div>
            <div class="header-subtitle">Mobile Control Panel</div>
        </div>

        <!-- Status Grid -->
        <div class="status-grid">
            <div class="status-card">
                <span class="status-icon">📶</span>
                <div class="status-value" id="wifi-status">连接中</div>
                <div class="status-label">WiFi状态</div>
            </div>
            <div class="status-card">
                <span class="status-icon">🔧</span>
                <div class="status-value" id="stm32-status">离线</div>
                <div class="status-label">STM32状态</div>
            </div>
            <div class="status-card">
                <span class="status-icon">⏱️</span>
                <div class="status-value" id="uptime">00:00</div>
                <div class="status-label">运行时间</div>
            </div>
        </div>

        <!-- Door Control -->
        <div class="control-section">
            <div class="section-title">
                <span>🔐</span>
                门禁控制
            </div>
            <div class="control-grid">
                <div class="control-card" onclick="unlockDoor()" data-tooltip="点击远程开门 (Enter)">
                    <span class="control-icon">🔓</span>
                    <div class="control-title">开门</div>
                    <div class="control-desc">远程解锁门禁</div>
                </div>
                <div class="control-card" onclick="lockDoor()" data-tooltip="点击紧急锁定 (Space)">
                    <span class="control-icon">🔒</span>
                    <div class="control-title">锁定</div>
                    <div class="control-desc">紧急锁定系统</div>
                </div>
                <div class="control-card" onclick="resetFusion()" data-tooltip="重置融合认证状态 (R)">
                    <span class="control-icon">🔄</span>
                    <div class="control-title">重置融合</div>
                    <div class="control-desc">清除认证状态</div>
                </div>
            </div>
        </div>

        <!-- System Control -->
        <div class="control-section">
            <div class="section-title">
                <span>⚙️</span>
                系统控制
            </div>
            <div class="control-grid">
                <div class="control-card" onclick="getSystemStatus()" data-tooltip="查看ESP32和STM32状态 (S)">
                    <span class="control-icon">📊</span>
                    <div class="control-title">系统状态</div>
                    <div class="control-desc">查看设备信息</div>
                </div>
                <div class="control-card" onclick="rebootESP()" data-tooltip="重启ESP32设备 (Ctrl+Shift+R)">
                    <span class="control-icon">🔄</span>
                    <div class="control-title">重启ESP32</div>
                    <div class="control-desc">重新启动设备</div>
                </div>
                <div class="control-card" onclick="factoryReset()" data-tooltip="⚠️ 恢复出厂设置，清除所有配置">
                    <span class="control-icon">⚠️</span>
                    <div class="control-title">恢复出厂</div>
                    <div class="control-desc">清除所有设置</div>
                </div>
            </div>
        </div>

        <!-- WiFi Settings -->
        <div class="settings-card">
            <div class="settings-title">
                <span>📡</span>
                WiFi设置
            </div>
            <div class="form-group">
                <label class="form-label">WiFi名称 (SSID)</label>
                <input type="text" class="form-input" id="ssid" placeholder="输入WiFi名称" value="iPhone">
            </div>
            <div class="form-group">
                <label class="form-label">WiFi密码</label>
                <input type="password" class="form-input" id="password" placeholder="输入WiFi密码" value="12345678">
            </div>
            <div class="settings-buttons">
                <button class="control-card" onclick="setWifi()" style="padding: 12px; margin: 0; min-height: auto;" data-tooltip="保存WiFi配置到ESP32 (Ctrl+S)">
                    <span class="control-icon">💾</span>
                    <div class="control-title" style="font-size: 14px;">保存配置</div>
                </button>
                <button class="control-card" onclick="getWifi()" style="padding: 12px; margin: 0; min-height: auto;" data-tooltip="查询当前WiFi状态 (Ctrl+W)">
                    <span class="control-icon">🔍</span>
                    <div class="control-title" style="font-size: 14px;">查询状态</div>
                </button>
            </div>
        </div>

        <!-- Logs -->
        <div class="logs-card">
            <div class="logs-title">
                <span>📋</span>
                系统日志
            </div>
            <div class="logs-container" id="log-container">
                <div class="log-entry">
                    <span class="log-time">[00:00:00]</span>
                    <span class="log-level log-level-info">INFO</span>
                    <span class="log-message">Web界面已加载，等待系统初始化...</span>
                </div>
            </div>
        </div>

        <!-- Footer -->
        <div class="footer">
            <span class="footer-icon">⚡</span>
            Powered by ESP32 & STM32 | v2.0
        </div>
    </div>
</body>

    <script>
        // 全局状态管理
        let systemStatus = {
            wifiConnected: false,
            stm32Online: false,
            uptime: '00:00',
            lastUpdate: Date.now()
        };

        // 初始化应用
        function initApp() {
            addLog('系统初始化完成', 'success');
            updateSystemStatus();
            setInterval(updateUptime, 1000);

            // 添加触摸反馈
            document.addEventListener('touchstart', function() {}, false);

            // 页面可见性变化时更新状态
            document.addEventListener('visibilitychange', function() {
                if (!document.hidden) {
                    updateSystemStatus();
                }
            });
        }

        // API调用封装
        function apiCall(endpoint, data, method) {
            return new Promise((resolve, reject) => {
                const xhr = new XMLHttpRequest();
                xhr.open(method || 'GET', endpoint, true);
                xhr.setRequestHeader('Content-Type', 'application/json');

                xhr.onload = function() {
                    try {
                        const response = JSON.parse(xhr.responseText);
                        if (response.success) {
                            resolve(response);
                        } else {
                            reject(new Error(response.message || 'API调用失败'));
                        }
                    } catch (e) {
                        reject(new Error('响应解析失败'));
                    }
                };

                xhr.onerror = function() {
                    reject(new Error('网络请求失败'));
                };

                xhr.timeout = 10000;
                xhr.ontimeout = function() {
                    reject(new Error('请求超时'));
                };

                if (data) {
                    xhr.send(JSON.stringify(data));
                } else {
                    xhr.send();
                }
            });
        }

        // 添加日志
        function addLog(message, level = 'info') {
            const logContainer = document.getElementById('log-container');
            const now = new Date();
            const timeStr = now.toLocaleTimeString('zh-CN', {
                hour12: false,
                hour: '2-digit',
                minute: '2-digit',
                second: '2-digit'
            });

            const logEntry = document.createElement('div');
            logEntry.className = 'log-entry';
            logEntry.innerHTML = `
                <span class="log-time">[${timeStr}]</span>
                <span class="log-level log-level-${level}">${level.toUpperCase()}</span>
                <span class="log-message">${message}</span>
            `;

            logContainer.appendChild(logEntry);
            logContainer.scrollTop = logContainer.scrollHeight;

            // 限制日志条数
            while (logContainer.children.length > 50) {
                logContainer.removeChild(logContainer.firstChild);
            }
        }

        // 更新系统状态显示
        function updateSystemStatus() {
            // 更新WiFi状态
            apiCall('/api/wifi')
                .then(response => {
                    const ssid = response.data?.ssid || '未配置';
                    document.getElementById('wifi-status').textContent = ssid;
                    systemStatus.wifiConnected = ssid !== '未配置';
                    addLog(`WiFi状态: ${ssid}`, 'info');
                })
                .catch(error => {
                    document.getElementById('wifi-status').textContent = '连接失败';
                    addLog(`WiFi状态查询失败: ${error.message}`, 'error');
                });

            // 更新系统状态
            apiCall('/api/status')
                .then(response => {
                    const data = response.data;
                    document.getElementById('stm32-status').textContent = '在线';
                    systemStatus.stm32Online = true;

                    // 更新运行时间（如果有的话）
                    if (data.uptime) {
                        systemStatus.uptime = data.uptime;
                        document.getElementById('uptime').textContent = data.uptime;
                    }

                    addLog(`系统状态更新: 芯片型号 ${data.chip_model}, ${data.flash_size}MB Flash`, 'success');
                })
                .catch(error => {
                    document.getElementById('stm32-status').textContent = '离线';
                    systemStatus.stm32Online = false;
                    addLog(`系统状态查询失败: ${error.message}`, 'warning');
                });
        }

        // 更新运行时间
        function updateUptime() {
            const now = Date.now();
            const elapsed = Math.floor((now - systemStatus.lastUpdate) / 1000);
            const minutes = Math.floor(elapsed / 60);
            const seconds = elapsed % 60;
            systemStatus.uptime = `${minutes.toString().padStart(2, '0')}:${seconds.toString().padStart(2, '0')}`;
            document.getElementById('uptime').textContent = systemStatus.uptime;
        }

        // 显示加载状态
        function showLoading(button, text = '执行中...') {
            const originalText = button.innerHTML;
            button.innerHTML = `<span class="loading"></span> ${text}`;
            button.disabled = true;
            button.style.opacity = '0.7';

            return () => {
                button.innerHTML = originalText;
                button.disabled = false;
                button.style.opacity = '1';
            };
        }

        // 门禁控制函数
        async function unlockDoor() {
            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '开门中...');

            try {
                await apiCall('/api/unlock', null, 'POST');
                addLog('门禁已解锁', 'success');

                // 触觉反馈（如果支持）
                if (navigator.vibrate) {
                    navigator.vibrate(200);
                }

                // 短暂延迟后恢复按钮
                setTimeout(restoreButton, 1000);

            } catch (error) {
                addLog(`开门失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        async function lockDoor() {
            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '锁定中...');

            try {
                await apiCall('/api/lock', null, 'POST');
                addLog('门禁已锁定', 'warning');
                setTimeout(restoreButton, 1000);
            } catch (error) {
                addLog(`锁定失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        async function resetFusion() {
            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '重置中...');

            try {
                await apiCall('/api/reset-fusion', null, 'POST');
                addLog('融合状态已重置', 'info');
                setTimeout(restoreButton, 1000);
            } catch (error) {
                addLog(`重置失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        // 系统控制函数
        async function getSystemStatus() {
            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '查询中...');

            try {
                await updateSystemStatus();
                addLog('系统状态已刷新', 'success');
                setTimeout(restoreButton, 500);
            } catch (error) {
                addLog(`状态查询失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        async function rebootESP() {
            if (!confirm('确定要重启ESP32吗？系统将短暂不可用。')) {
                return;
            }

            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '重启中...');

            try {
                await apiCall('/api/reboot', null, 'POST');
                addLog('ESP32正在重启...', 'warning');

                // 显示重启进度
                let countdown = 10;
                const countdownInterval = setInterval(() => {
                    button.innerHTML = `<span class="loading"></span> 重启中... ${countdown}s`;
                    countdown--;
                    if (countdown < 0) {
                        clearInterval(countdownInterval);
                        addLog('ESP32重启完成，正在刷新页面...', 'success');
                        restoreButton();
                        // 短暂延迟后自动刷新页面
                        setTimeout(() => {
                            window.location.reload();
                        }, 500);
                    }
                }, 1000);

            } catch (error) {
                addLog(`重启失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        async function factoryReset() {
            if (!confirm('⚠️ 警告：恢复出厂设置将清除所有配置！\n\n确定要继续吗？')) {
                return;
            }

            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '重置中...');

            try {
                await apiCall('/api/factory-reset', null, 'POST');
                addLog('正在执行出厂重置...', 'critical');

                // 显示重置进度
                let countdown = 15;
                const countdownInterval = setInterval(() => {
                    button.innerHTML = `<span class="loading"></span> 重置中... ${countdown}s`;
                    countdown--;
                    if (countdown < 0) {
                        clearInterval(countdownInterval);
                        addLog('出厂重置完成，系统将重启并刷新页面...', 'critical');
                        restoreButton();
                        // 短暂延迟后自动刷新页面
                        setTimeout(() => {
                            window.location.reload();
                        }, 1000);
                    }
                }, 1000);

            } catch (error) {
                addLog(`出厂重置失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        // WiFi设置函数
        async function setWifi() {
            const ssid = document.getElementById('ssid').value.trim();
            const password = document.getElementById('password').value;

            if (!ssid) {
                alert('请输入WiFi名称');
                return;
            }

            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '保存中...');

            try {
                await apiCall('/api/wifi', { ssid, password }, 'POST');
                addLog(`WiFi配置已保存: ${ssid}`, 'success');
                setTimeout(restoreButton, 1000);

                // 延迟更新状态
                setTimeout(updateSystemStatus, 2000);

            } catch (error) {
                addLog(`WiFi配置保存失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        async function getWifi() {
            const button = event.target.closest('.control-card');
            const restoreButton = showLoading(button, '查询中...');

            try {
                await updateSystemStatus();
                addLog('WiFi状态已刷新', 'info');
                setTimeout(restoreButton, 500);
            } catch (error) {
                addLog(`WiFi状态查询失败: ${error.message}`, 'error');
                restoreButton();
            }
        }

        // 检测设备类型
        function detectDeviceType() {
            const ua = navigator.userAgent;
            const isMobile = /Android|webOS|iPhone|iPad|iPod|BlackBerry|IEMobile|Opera Mini/i.test(ua);
            const isTablet = /iPad|Android(?=.*\bMobile\b)|Tablet|PlayBook/i.test(ua);
            return {
                isMobile: isMobile && !isTablet,
                isTablet: isTablet,
                isDesktop: !isMobile && !isTablet,
                touchSupport: 'ontouchstart' in window
            };
        }

        // 应用设备特定的优化
        function applyDeviceOptimizations() {
            const device = detectDeviceType();

            if (device.isDesktop) {
                // 桌面端优化
                document.body.classList.add('desktop-mode');

                // 添加键盘快捷键
                document.addEventListener('keydown', function(e) {
                    // Ctrl+R 或 F5 刷新状态
                    if ((e.ctrlKey && e.key === 'r') || e.key === 'F5') {
                        e.preventDefault();
                        addLog('快捷键: 刷新系统状态', 'info');
                        updateSystemStatus();
                    }

                    // Ctrl+Shift+R 重启ESP32
                    if (e.ctrlKey && e.shiftKey && e.key === 'R') {
                        e.preventDefault();
                        if (confirm('确定要重启ESP32吗？')) {
                            rebootESP();
                        }
                    }

                    // Ctrl+L 清空日志
                    if (e.ctrlKey && e.key === 'l') {
                        e.preventDefault();
                        if (confirm('确定要清空所有日志吗？')) {
                            document.getElementById('log-container').innerHTML = '';
                            addLog('日志已清空', 'info');
                        }
                    }

                    // Ctrl+S 保存WiFi配置
                    if (e.ctrlKey && e.key === 's') {
                        e.preventDefault();
                        addLog('快捷键: 保存WiFi配置', 'info');
                        setWifi();
                    }

                    // Ctrl+W 查询WiFi状态
                    if (e.ctrlKey && e.key === 'w') {
                        e.preventDefault();
                        addLog('快捷键: 查询WiFi状态', 'info');
                        getWifi();
                    }

                    // S 键查看系统状态
                    if (e.key === 's' || e.key === 'S') {
                        e.preventDefault();
                        addLog('快捷键: 查看系统状态', 'info');
                        getSystemStatus();
                    }

                    // R 键重置融合
                    if (e.key === 'r' || e.key === 'R') {
                        e.preventDefault();
                        addLog('快捷键: 重置融合状态', 'info');
                        resetFusion();
                    }

                    // Enter 键开门
                    if (e.key === 'Enter') {
                        e.preventDefault();
                        addLog('快捷键: 远程开门', 'success');
                        unlockDoor();
                    }

                    // Space 键锁定
                    if (e.key === ' ') {
                        e.preventDefault();
                        addLog('快捷键: 紧急锁定', 'warning');
                        lockDoor();
                    }

                    // Escape 键清空日志
                    if (e.key === 'Escape') {
                        e.preventDefault();
                        const logs = document.getElementById('log-container');
                        if (logs.children.length > 0) {
                            logs.innerHTML = '';
                            addLog('快捷键: 清空日志', 'info');
                        }
                    }
                });

                // 更好的鼠标悬停效果
                const cards = document.querySelectorAll('.control-card, .status-card');
                cards.forEach(card => {
                    card.addEventListener('mouseenter', function() {
                        this.style.transform = 'translateY(-8px) scale(1.02)';
                    });

                    card.addEventListener('mouseleave', function() {
                        this.style.transform = '';
                    });
                });

                // 双击状态卡片快速刷新
                document.querySelectorAll('.status-card').forEach(card => {
                    card.addEventListener('dblclick', function() {
                        addLog('双击刷新状态', 'info');
                        updateSystemStatus();
                    });
                });

            } else {
                // 移动端优化
                document.body.classList.add('mobile-mode');

                // 禁用双击缩放
                let lastTouchEnd = 0;
                document.addEventListener('touchend', function(event) {
                    const now = Date.now();
                    if (now - lastTouchEnd <= 300) {
                        event.preventDefault();
                    }
                    lastTouchEnd = now;
                }, false);

                // 长按状态卡片显示详细信息
                document.querySelectorAll('.status-card').forEach(card => {
                    let longPressTimer;
                    card.addEventListener('touchstart', function() {
                        longPressTimer = setTimeout(() => {
                            const statusType = this.querySelector('.status-label').textContent;
                            const statusValue = this.querySelector('.status-value').textContent;
                            addLog(`状态详情 - ${statusType}: ${statusValue}`, 'info');

                            // 触觉反馈
                            if (navigator.vibrate) {
                                navigator.vibrate(50);
                            }
                        }, 500);
                    });

                    card.addEventListener('touchend', function() {
                        clearTimeout(longPressTimer);
                    });

                    card.addEventListener('touchmove', function() {
                        clearTimeout(longPressTimer);
                    });
                });
            }

            addLog(`设备检测: ${device.isDesktop ? '桌面端' : device.isTablet ? '平板端' : '移动端'}`, 'info');
        }

        // WebSocket连接管理
        let websocket = null;
        let reconnectAttempts = 0;
        const maxReconnectAttempts = 5;

        // 初始化WebSocket连接
        function initWebSocket() {
            if (websocket && websocket.readyState === WebSocket.OPEN) {
                return; // 已经连接
            }

            const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
            const wsUrl = `${protocol}//${window.location.host}/ws`;

            try {
                websocket = new WebSocket(wsUrl);

                websocket.onopen = function(event) {
                    console.log('WebSocket connected');
                    addLog('WebSocket连接已建立', 'success');
                    reconnectAttempts = 0;

                    // 发送连接消息
                    websocket.send('CONNECT');
                };

                websocket.onmessage = function(event) {
                    try {
                        const data = JSON.parse(event.data);
                        handleWebSocketMessage(data);
                    } catch (e) {
                        console.warn('Invalid WebSocket message:', event.data);
                    }
                };

                websocket.onclose = function(event) {
                    console.log('WebSocket closed:', event.code, event.reason);
                    addLog('WebSocket连接已断开', 'warning');

                    // 自动重连
                    if (reconnectAttempts < maxReconnectAttempts) {
                        reconnectAttempts++;
                        addLog(`尝试重连 (${reconnectAttempts}/${maxReconnectAttempts})`, 'info');
                        setTimeout(initWebSocket, 2000 * reconnectAttempts);
                    } else {
                        addLog('WebSocket重连失败，请刷新页面', 'error');
                    }
                };

                websocket.onerror = function(error) {
                    console.error('WebSocket error:', error);
                    addLog('WebSocket连接错误', 'error');
                };

            } catch (e) {
                console.error('WebSocket initialization failed:', e);
                addLog('WebSocket初始化失败', 'error');
            }
        }

        // 处理WebSocket消息
        function handleWebSocketMessage(data) {
            switch (data.type) {
                case 'log':
                    // 实时日志消息
                    addRealtimeLog(data.level, data.message, data.timestamp, data.source);
                    break;

                case 'status':
                    // 状态更新消息
                    updateSystemStatus(data.data);
                    break;

                default:
                    console.log('Unknown WebSocket message type:', data.type);
            }
        }

        // 添加实时日志
        function addRealtimeLog(level, message, timestamp, source) {
            const logContainer = document.getElementById('log-container');
            const now = new Date();

            // 如果没有提供时间戳，使用当前时间
            const timeStr = timestamp || now.toLocaleTimeString('zh-CN', {
                hour12: false,
                hour: '2-digit',
                minute: '2-digit',
                second: '2-digit'
            });

            const logEntry = document.createElement('div');
            logEntry.className = 'log-entry realtime-log';

            // 添加来源标识
            const sourceBadge = source ? `<span class="log-source">${source}</span>` : '';

            logEntry.innerHTML = `
                <span class="log-time">[${timeStr}]</span>
                ${sourceBadge}
                <span class="log-level log-level-${level.toLowerCase()}">${level}</span>
                <span class="log-message">${message}</span>
            `;

            logContainer.appendChild(logEntry);
            logContainer.scrollTop = logContainer.scrollHeight;

            // 限制日志条数
            while (logContainer.children.length > 100) {
                logContainer.removeChild(logContainer.firstChild);
            }

            // 添加视觉反馈
            logEntry.style.animation = 'slideIn 0.3s ease-out';
        }

        // 页面加载完成初始化
        document.addEventListener('DOMContentLoaded', function() {
            initApp();
            applyDeviceOptimizations();
            initWebSocket();
        });

        // 窗口大小改变时重新应用优化
        window.addEventListener('resize', function() {
            setTimeout(applyDeviceOptimizations, 100);
        });

        // 添加全局错误处理
        window.addEventListener('error', function(e) {
            addLog(`JavaScript错误: ${e.message}`, 'error');
        });

        window.addEventListener('unhandledrejection', function(e) {
            addLog(`未处理的Promise错误: ${e.reason}`, 'error');
        });

        // 添加页面可见性API支持
        document.addEventListener('visibilitychange', function() {
            if (document.hidden) {
                addLog('页面切换到后台', 'info');
            } else {
                addLog('页面回到前台，刷新状态', 'info');
                updateSystemStatus();
            }
        });
    </script>
</body>
</html>
)html";

/* ========== 内部函数实现 ========== */

/**
 * @brief 发送命令到STM32
 */
static esp_err_t send_command_to_stm32(const char *command)
{
    if (!command) {
        return ESP_ERR_INVALID_ARG;
    }

    char cmd_with_newline[128];
    snprintf(cmd_with_newline, sizeof(cmd_with_newline), "%s\r\n", command);

    // 通过UART发送给STM32 (使用ESP-IDF UART API)
    // 假设UART_NUM_1用于与STM32通信
    int written = uart_write_bytes(UART_NUM_1, cmd_with_newline, strlen(cmd_with_newline));

    if (written > 0) {
        ESP_LOGI(TAG, "Command sent to STM32: %s (%d bytes)", command, written);
        return ESP_OK;
    } else {
        ESP_LOGE(TAG, "Failed to send command to STM32: %s", command);
        return ESP_FAIL;
    }
}

/* ========== HTTP处理器 ========== */

/**
 * @brief 首页处理器
 */
static esp_err_t index_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
    return ESP_OK;
}

/**
 * @brief WiFi API处理器
 */
static esp_err_t wifi_api_handler(httpd_req_t *req)
{
    char buf[512];
    int ret, remaining = req->content_len;

    if (req->method == HTTP_GET) {
        // 查询WiFi状态
        wifi_config_t wifi_config;
        esp_err_t err = esp_wifi_get_config(WIFI_IF_STA, &wifi_config);

        if (err == ESP_OK) {
            httpd_resp_set_type(req, "application/json");
            char ssid_str[33] = {0};
            memcpy(ssid_str, wifi_config.sta.ssid, sizeof(wifi_config.sta.ssid));
            char response[128];
            snprintf(response, sizeof(response),
                "{"
                "\"success\":true,"
                "\"data\":{"
                "\"ssid\":\"%s\","
                "\"connected\":true"
                "}"
                "}",
                ssid_str[0] ? ssid_str : "Not configured");
            httpd_resp_sendstr(req, response);
        } else {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to get WiFi config");
        }
    } else if (req->method == HTTP_POST) {
        // 设置WiFi配置
        size_t recv_len = (remaining < sizeof(buf)) ? remaining : sizeof(buf);
        if ((ret = httpd_req_recv(req, buf, recv_len)) <= 0) {
            if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
                httpd_resp_send_408(req);
            }
            return ESP_FAIL;
        }

        // 简单JSON解析
        char ssid[33] = {0};
        char password[64] = {0};

        char *ssid_start = strstr(buf, "\"ssid\":\"");
        char *password_start = strstr(buf, "\"password\":\"");

        if (ssid_start && password_start) {
            ssid_start += 8;
            char *ssid_end = strstr(ssid_start, "\"");
            if (ssid_end) {
                size_t ssid_len = ssid_end - ssid_start;
                if (ssid_len < sizeof(ssid)) {
                    strncpy(ssid, ssid_start, ssid_len);
                }
            }

            password_start += 12;
            char *password_end = strstr(password_start, "\"");
            if (password_end) {
                size_t password_len = password_end - password_start;
                if (password_len < sizeof(password)) {
                    strncpy(password, password_start, password_len);
                }
            }

            // 保存到NVS
            nvs_handle_t nvs_handle;
            esp_err_t err = nvs_open("wifi_config", NVS_READWRITE, &nvs_handle);
            if (err == ESP_OK) {
                nvs_set_str(nvs_handle, "ssid", ssid);
                nvs_set_str(nvs_handle, "password", password);
                nvs_commit(nvs_handle);
                nvs_close(nvs_handle);

                httpd_resp_set_type(req, "application/json");
                httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"WiFi config saved. Reboot to apply.\"}");
                ESP_LOGI(TAG, "WiFi config saved: SSID=%s", ssid);
            } else {
                httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to save config");
                ESP_LOGE(TAG, "Failed to save WiFi config: %s", esp_err_to_name(err));
            }
        } else {
            httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON format");
        }
    }

    return ESP_OK;
}

/**
 * @brief 系统状态API处理器
 */
static esp_err_t status_api_handler(httpd_req_t *req)
{
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);

    uint32_t heap_free = esp_get_free_heap_size();
    uint32_t heap_min = esp_get_minimum_free_heap_size();

    uint32_t flash_size = 0;
    esp_flash_get_size(NULL, &flash_size);

    char response[512];
    snprintf(response, sizeof(response),
        "{"
        "\"success\":true,"
        "\"data\":{"
        "\"chip_model\":%d,"
        "\"cores\":%d,"
        "\"revision\":%d,"
        "\"flash_size\":%"PRIu32","
        "\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\","
        "\"heap_free\":%"PRIu32","
        "\"heap_min\":%"PRIu32""
        "}"
        "}",
        chip_info.model, chip_info.cores, chip_info.revision,
        flash_size / (1024 * 1024),
        mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
        heap_free, heap_min);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, response);
    return ESP_OK;
}

/**
 * @brief 重启API处理器
 */
static esp_err_t reboot_api_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"Rebooting...\"}");

    // 延迟重启
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();

    return ESP_OK;
}

/**
 * @brief 恢复出厂设置API处理器
 */
static esp_err_t factory_reset_api_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"Factory reset initiated\"}");

    // 延迟执行
    vTaskDelay(pdMS_TO_TICKS(1000));
    nvs_flash_erase();
    nvs_flash_init();
    esp_restart();

    return ESP_OK;
}

/**
 * @brief 远程开门API处理器
 */
static esp_err_t unlock_api_handler(httpd_req_t *req)
{
    esp_err_t ret = send_command_to_stm32("UNLOCK");
    if (ret == ESP_OK) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"Unlock command sent\"}");
    } else {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send unlock command");
    }
    return ESP_OK;
}

/**
 * @brief 紧急锁定API处理器
 */
static esp_err_t lock_api_handler(httpd_req_t *req)
{
    esp_err_t ret = send_command_to_stm32("LOCK");
    if (ret == ESP_OK) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"Lock command sent\"}");
    } else {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send lock command");
    }
    return ESP_OK;
}

/**
 * @brief 重置融合API处理器
 */
static esp_err_t reset_fusion_api_handler(httpd_req_t *req)
{
    esp_err_t ret = send_command_to_stm32("RESET_FUSION");
    if (ret == ESP_OK) {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"success\":true,\"message\":\"Fusion reset command sent\"}");
    } else {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to send reset fusion command");
    }
    return ESP_OK;
}

/* ========== URI映射 ========== */

static const httpd_uri_t basic_handlers[] = {
    // 网页路由
    {
        .uri       = "/",
        .method    = HTTP_GET,
        .handler   = index_get_handler,
        .user_ctx  = NULL
    },

    // WiFi API
    {
        .uri       = "/api/wifi",
        .method    = HTTP_GET,
        .handler   = wifi_api_handler,
        .user_ctx  = NULL
    },
    {
        .uri       = "/api/wifi",
        .method    = HTTP_POST,
        .handler   = wifi_api_handler,
        .user_ctx  = NULL
    },

    // 系统API
    {
        .uri       = "/api/status",
        .method    = HTTP_GET,
        .handler   = status_api_handler,
        .user_ctx  = NULL
    },
    {
        .uri       = "/api/reboot",
        .method    = HTTP_POST,
        .handler   = reboot_api_handler,
        .user_ctx  = NULL
    },
    {
        .uri       = "/api/factory-reset",
        .method    = HTTP_POST,
        .handler   = factory_reset_api_handler,
        .user_ctx  = NULL
    },

    // 门禁控制API
    {
        .uri       = "/api/unlock",
        .method    = HTTP_POST,
        .handler   = unlock_api_handler,
        .user_ctx  = NULL
    },
    {
        .uri       = "/api/lock",
        .method    = HTTP_POST,
        .handler   = lock_api_handler,
        .user_ctx  = NULL
    },
    {
        .uri       = "/api/reset-fusion",
        .method    = HTTP_POST,
        .handler   = reset_fusion_api_handler,
        .user_ctx  = NULL
    }
};

/* ========== 公共函数实现 ========== */

httpd_handle_t start_web_server(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.max_open_sockets = 4;

    ESP_LOGI(TAG, "Starting web server on port %d", config.server_port);

    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) == ESP_OK) {
        // 注册所有URI处理器
        size_t num_handlers = sizeof(basic_handlers) / sizeof(httpd_uri_t);
        ESP_LOGI(TAG, "Registering %d URI handlers", num_handlers);

        for (size_t i = 0; i < num_handlers; i++) {
            esp_err_t ret = httpd_register_uri_handler(server, &basic_handlers[i]);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to register handler for %s: %s",
                        basic_handlers[i].uri, esp_err_to_name(ret));
            }
        }

        ESP_LOGI(TAG, "Web server started successfully");
        return server;
    }

    ESP_LOGE(TAG, "Failed to start web server");
    return NULL;
}

void stop_web_server(httpd_handle_t server)
{
    if (server) {
        httpd_stop(server);
        ESP_LOGI(TAG, "Web server stopped");
    }
}