# 🔧 Web服务器基础功能测试

## 🎯 测试目标

验证ESP32 Web服务器的基础功能是否正常工作，包括：
- HTTP服务器启动
- 基础HTML页面服务
- 简单API接口

## 📋 测试步骤

### 1️⃣ **编译测试**
```bash
cd esp32_gateway_new
idf.py build
```

**预期结果**：
```
[100%] Built target main.elf
Project build complete. To flash, run:
 idf.py -p (PORT) flash
```

### 2️⃣ **烧录固件**
```bash
idf.py -p COM13 flash
```

**预期结果**：
```
Flashing binaries to serial port COM13 (app, partition table, bootloader 0%)...
Flashing binaries to serial port COM13 (app, partition table, bootloader 100%)...
Hard resetting via RTS pin...
```

### 3️⃣ **查看启动日志**
打开ESP32监视器，查看启动日志：
```bash
idf.py -p COM13 monitor
```

**预期日志**：
```
I (456) GATEWAY: ========================================
I (457) GATEWAY:   ESP32-S3 WiFi Gateway
I (458) GATEWAY: ========================================
...
I (1234) GATEWAY: WiFi connected, IP: 172.20.10.2
I (1235) WEB_SERVER: Starting web server on port 80
I (1240) WEB_SERVER: Web server started successfully
I (1245) GATEWAY: System ready, waiting for connections...
```

### 4️⃣ **Web访问测试**

**在手机或电脑浏览器中访问**：
```
http://172.20.10.2
```
（IP地址根据ESP32实际获得的IP而定）

**预期结果**：
- 页面标题：`ESP32 Door Access`
- 显示内容：`Smart Door Access System` + `Web interface is loading...`

### 5️⃣ **API测试**

**测试状态API**：
```
http://172.20.10.2/api/status
```

**预期结果**（JSON格式）：
```json
{
  "status": "ok",
  "message": "Web server is running"
}
```

## ✅ 测试结果

| 测试项 | 状态 | 结果 |
|-------|------|------|
| 编译成功 | ⬜ |  |
| 烧录成功 | ⬜ |  |
| Web服务器启动 | ⬜ |  |
| HTML页面访问 | ⬜ |  |
| API接口响应 | ⬜ |  |

## 🐛 常见问题

### 1. **编译失败**
**错误**：`fatal error: esp_http_server.h: No such file or directory`

**原因**：ESP-IDF版本问题

**解决**：
```bash
# 检查ESP-IDF版本
idf.py --version

# 如果版本过旧，更新ESP-IDF
# 或修改include路径
```

### 2. **Web服务器启动失败**
**日志**：`Failed to start web server`

**原因**：端口80被占用或内存不足

**解决**：
```c
// 修改web_server.c中的端口
config.server_port = 8080;  // 改为8080端口
```

### 3. **无法访问网页**
**原因**：IP地址不正确或防火墙

**解决**：
```bash
# 在ESP32日志中查找正确的IP
I (XXXX) GATEWAY: WiFi connected, IP: xxx.xxx.xxx.xxx
```

## 📱 移动端测试

### 步骤：
1. 确保手机和ESP32在同一WiFi网络
2. 在手机浏览器中输入ESP32的IP地址
3. 观察页面是否正确显示

### 兼容性：
- ✅ iOS Safari
- ✅ Android Chrome
- ✅ Windows Edge
- ✅ macOS Safari

## 🔧 开发环境要求

- **ESP-IDF**: v4.4 或更高版本
- **编译器**: xtensa-esp32-elf-gcc
- **Python**: 3.8+ (用于idf.py)
- **串口工具**: ESP32监视器或PuTTY

## 📝 下一步计划

完成基础测试后，将逐步添加：

1. **完整UI界面**：美观的移动端HTML/CSS/JS
2. **API功能**：WiFi配置、系统控制、门禁操作
3. **WebSocket**：实时日志推送
4. **远程访问**：阿里云域名配置

---

**测试完成后，请更新上述测试结果表格！** 🎯

**如果所有测试通过，我们就可以继续开发完整的Web界面了！** 🚀
