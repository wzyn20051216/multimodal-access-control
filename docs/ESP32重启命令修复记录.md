# 🔧 ESP32重启命令响应问题修复

## 🐛 问题描述

**现象**：点击"重启ESP32"按钮后，ESP32没有任何日志输出，客户端也收不到响应。

**原因**：
- 原代码在`handle_reboot()`函数中调用`vTaskDelay(2000)`阻塞2秒
- 阻塞发生在设置响应消息之后，但**发送响应之前**
- 导致响应还没发送就已经重启了

## ✅ 修复方案

### 修改架构

**原流程**（有问题）：
```
接收ESP_REBOOT
  ↓
handle_reboot():
  - 设置响应消息
  - 打印日志
  - vTaskDelay(2000) ← 阻塞2秒
  - esp_restart() ← 重启
  ↓
返回main.c（永远到不了）
  - send() ← 发送响应（没执行）
```

**新流程**（已修复）：
```
接收ESP_REBOOT
  ↓
handle_reboot():
  - 设置响应消息
  - 打印日志
  - g_reboot_pending = true ← 设置标志
  - 立即返回
  ↓
main.c:
  - send() ← 发送响应✅
  - esp_commands_process_pending()
    ↓
    检测到g_reboot_pending = true
    - vTaskDelay(1000) ← 等待1秒
    - esp_restart() ← 重启✅
```

### 代码修改

#### 1. esp_commands.c - 添加全局标志
```c
/* ========== 全局变量 ========== */
static bool g_reboot_pending = false;
static bool g_factory_reset_pending = false;
```

#### 2. esp_commands.c - 添加处理函数
```c
void esp_commands_process_pending(void)
{
    if (g_reboot_pending) {
        ESP_LOGI(TAG, "Executing pending reboot...");
        vTaskDelay(pdMS_TO_TICKS(1000));  // 等待1秒确保响应发送完成
        esp_restart();
    }
    
    if (g_factory_reset_pending) {
        ESP_LOGI(TAG, "Executing pending factory reset...");
        vTaskDelay(pdMS_TO_TICKS(1000));
        // 执行恢复出厂...
        esp_restart();
    }
}
```

#### 3. handle_reboot() - 不阻塞
```c
static bool handle_reboot(char *response, size_t size)
{
    snprintf(response, size, "OK: Rebooting in 1 second...\n");
    ESP_LOGI(TAG, "Reboot requested, will restart after sending response");
    
    // 设置挂起标志，不在这里阻塞
    g_reboot_pending = true;
    
    return true;  // 立即返回
}
```

#### 4. main.c - 发送后处理挂起操作
```c
if (esp_commands_handle(...)) {
    ESP_LOGI(TAG, "ESP command handled");
    
    // 发送响应
    if (strlen(response_buf) > 0) {
        send(s_client_sock, response_buf, strlen(response_buf), 0);
    }
    
    // 处理挂起的操作（如重启）
    esp_commands_process_pending();
}
```

## 📊 修复后的日志输出

### 点击"重启ESP32"后

**Python上位机**：
```
[系统] ⚠️ ESP32正在重启...
弹出提示："✅ ESP32正在重启，请等待5-10秒后重新连接"
```

**ESP32监视器**：
```
I (12345) ESP_CMD: Processing command: ESP_REBOOT
I (12346) ESP_CMD: Reboot requested, will restart after sending response
I (12347) GATEWAY: ESP command handled
I (12348) ESP_CMD: Executing pending reboot...

[1秒后]

ESP-ROM:esp32s3-20210327
Build:Mar 27 2021
...
I (500) GATEWAY: ========================================
I (501) GATEWAY:   ESP32-S3 WiFi Gateway
...
I (3500) GATEWAY: WiFi connected, IP: 172.20.10.2
I (3505) GATEWAY: System ready, waiting for connections...
```

## ✅ 验证测试

### 测试步骤
1. 烧录修复后的固件
2. 启动Python上位机并连接
3. 点击"🔄 重启ESP32"
4. 观察日志

### 预期结果
- ✅ ESP32日志显示"Reboot requested"
- ✅ ESP32日志显示"Executing pending reboot..."
- ✅ 1秒后ESP32重启
- ✅ Python收到响应"OK: Rebooting in 1 second..."
- ✅ 重启后WiFi自动重连

## 📝 同样适用的功能

此修复同样应用于：
- ✅ `ESP_REBOOT` - 重启ESP32
- ✅ `ESP_FACTORY_RESET` - 恢复出厂设置

两个功能都采用相同的"延迟执行"机制。

## 🎯 技术要点

1. **异步执行**：需要延迟的操作不在命令处理函数中执行
2. **标志位**：使用全局标志位记录挂起的操作
3. **确保响应**：先发送响应，再执行延迟操作
4. **用户体验**：客户端能收到明确的反馈

---

**修复完成时间**：2025-11-08  
**影响范围**：ESP32命令处理模块  
**向后兼容**：完全兼容

