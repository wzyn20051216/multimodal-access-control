# 🔧 完整Web服务器功能测试

## 🎯 测试目标

验证ESP32 Web服务器的完整功能，包括：
- HTTP服务器启动和页面服务
- RESTful API接口（WiFi、系统控制、门禁控制）
- 移动端友好的Web界面
- 与STM32的UART通信

## 📋 测试步骤

### 1️⃣ **编译并烧录**
```bash
cd esp32_gateway_new
idf.py build
idf.py -p COM13 flash
```

**预期结果**：
```
[100%] Built target main.elf
Flashing binaries to serial port COM13 (app, partition table, bootloader 100%)...
Hard resetting via RTS pin...
```

### 2️⃣ **查看启动日志**
```bash
idf.py -p COM13 monitor
```

**预期日志**：
```
I (XXXX) GATEWAY: ========================================
I (XXXX) GATEWAY:   ESP32-S3 WiFi Gateway
I (XXXX) GATEWAY: ========================================
...
I (XXXX) GATEWAY: WiFi connected, IP: 172.20.10.2
I (XXXX) WEB_SERVER: Starting web server on port 80
I (XXXX) WEB_SERVER: Registering 9 URI handlers
I (XXXX) WEB_SERVER: Web server started successfully
I (XXXX) GATEWAY: System ready, waiting for connections...
```

### 3️⃣ **Web界面访问测试**

**在手机或电脑浏览器中访问**：
```
http://[ESP32_IP地址]  # 例如: http://172.20.10.2
```

**预期结果**：
- ✅ 页面标题：`🗝️ 智能门禁系统`
- ✅ 响应式设计，在手机上正常显示
- ✅ 实时运行时间更新
- ✅ WiFi状态显示：`已连接`
- ✅ 日志区域显示初始化消息

## 🧪 API功能测试

### 4️⃣ **WiFi API测试**

#### 查询WiFi状态
```bash
curl http://172.20.10.2/api/wifi
```

**预期结果**：
```json
{
  "success": true,
  "data": {
    "ssid": "iPhone",
    "connected": true
  }
}
```

#### 设置WiFi配置
```bash
curl -X POST http://172.20.10.2/api/wifi \
  -H "Content-Type: application/json" \
  -d '{"ssid":"MyWiFi","password":"12345678"}'
```

**预期结果**：
```json
{
  "success": true,
  "message": "WiFi config saved. Reboot to apply."
}
```

### 5️⃣ **系统API测试**

#### 查询系统状态
```bash
curl http://172.20.10.2/api/status
```

**预期结果**：
```json
{
  "success": true,
  "data": {
    "chip_model": 9,
    "cores": 2,
    "revision": 3,
    "flash_size": 4,
    "mac": "98:88:E0:11:A6:9C",
    "heap_free": 123456,
    "heap_min": 65432
  }
}
```

#### 重启ESP32
```bash
curl -X POST http://172.20.10.2/api/reboot
```

**预期结果**：
```json
{
  "success": true,
  "message": "Rebooting..."
}
```

ESP32将在1秒后重启。

#### 恢复出厂设置
```bash
curl -X POST http://172.20.10.2/api/factory-reset
```

**预期结果**：
```json
{
  "success": true,
  "message": "Factory reset initiated"
}
```

ESP32将恢复出厂设置并重启。

### 6️⃣ **门禁控制API测试**

#### 远程开门
```bash
curl -X POST http://172.20.10.2/api/unlock
```

**预期结果**：
```json
{
  "success": true,
  "message": "Unlock command sent"
}
```

**ESP32日志**：
```
I (XXXX) WEB_SERVER: Command sent to STM32: UNLOCK (8 bytes)
```

#### 紧急锁定
```bash
curl -X POST http://172.20.10.2/api/lock
```

**预期结果**：
```json
{
  "success": true,
  "message": "Lock command sent"
}
```

#### 重置融合状态
```bash
curl -X POST http://172.20.10.2/api/reset-fusion
```

**预期结果**：
```json
{
  "success": true,
  "message": "Fusion reset command sent"
}
```

## 📱 Web界面功能测试

### 7️⃣ **手动测试**

**在浏览器中打开Web界面，测试以下功能**：

#### WiFi设置
1. ✅ 在"WiFi设置"区域输入SSID和密码
2. ✅ 点击"💾 保存WiFi"按钮
3. ✅ 观察日志显示"WiFi配置已保存"
4. ✅ 弹出确认对话框

#### 系统控制
1. ✅ 点击"📊 系统状态"按钮
2. ✅ 弹出系统信息对话框
3. ✅ 点击"🔄 重启ESP32"按钮
4. ✅ 弹出确认对话框，选择"是"
5. ✅ 页面显示重启提示

#### 门禁控制
1. ✅ 点击"🔓 开门"按钮
2. ✅ 观察日志显示"开门命令已发送"
3. ✅ 弹出成功提示
4. ✅ 类似的测试锁定和重置功能

#### 实时功能
1. ✅ 运行时间每秒更新
2. ✅ WiFi状态自动更新（每30秒）
3. ✅ 日志区域实时显示操作记录

## 🔍 STM32通信测试

### 8️⃣ **验证UART转发**

**使用Web界面发送门禁命令时，检查ESP32日志**：
```
I (XXXX) WEB_SERVER: Command sent to STM32: UNLOCK (8 bytes)
```

**同时检查STM32的UART1调试输出**：
```
[PROTOCOL] ← Remote UNLOCK
[PROTOCOL] Executing unlock command
```

## 📊 测试结果

| 测试项目 | 状态 | 备注 |
|---------|------|------|
| Web服务器启动 | ⬜ |  |
| HTML页面显示 | ⬜ |  |
| WiFi API (GET) | ⬜ |  |
| WiFi API (POST) | ⬜ |  |
| 系统状态API | ⬜ |  |
| 重启API | ⬜ |  |
| 恢复出厂API | ⬜ |  |
| 门禁控制API | ⬜ |  |
| Web界面交互 | ⬜ |  |
| 实时状态更新 | ⬜ |  |
| UART转发验证 | ⬜ |  |

## 🐛 常见问题

### 1. **页面无法访问**
**错误**：`ERR_CONNECTION_REFUSED`

**原因**：
- ESP32 IP地址不正确
- Web服务器启动失败
- 防火墙阻止访问

**解决**：
```bash
# 检查ESP32日志中的IP地址
I (XXXX) GATEWAY: WiFi connected, IP: xxx.xxx.xxx.xxx

# 尝试ping测试
ping xxx.xxx.xxx.xxx
```

### 2. **API返回500错误**
**原因**：UART通信失败

**解决**：
```bash
# 检查ESP32到STM32的UART连接
# 确保STM32正在运行
# 检查UART引脚连接是否正确
```

### 3. **WiFi设置后无响应**
**原因**：需要重启ESP32才能生效

**解决**：
```bash
# 设置WiFi后，点击"重启ESP32"按钮
# 或调用API: curl -X POST http://ip/api/reboot
```

### 4. **移动端显示异常**
**原因**：CSS兼容性问题

**解决**：
```css
/* 检查viewport设置 */
<meta name="viewport" content="width=device-width, initial-scale=1.0">
```

## 📱 兼容性测试

| 设备/浏览器 | 状态 | 备注 |
|-------------|------|------|
| iPhone Safari | ⬜ |  |
| Android Chrome | ⬜ |  |
| Windows Chrome | ⬜ |  |
| Windows Edge | ⬜ |  |
| macOS Safari | ⬜ |  |

## 📝 测试完成标记

- [ ] 所有API接口测试通过
- [ ] Web界面功能正常
- [ ] 移动端显示良好
- [ ] UART通信正常
- [ ] 无严重bug

---

**测试完成后，请更新上述表格并提交测试报告！** 🎯

**如果所有测试通过，Web服务器功能就完全就绪了！** 🚀
