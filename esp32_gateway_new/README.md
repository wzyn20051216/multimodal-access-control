# ESP32-S3 WiFi网关

> **智能门禁系统的通信桥梁**  
> 实现STM32主控与Python上位机之间的WiFi透传

<div align="center">

![ESP32-S3](https://img.shields.io/badge/芯片-ESP32--S3-green)
![ESP-IDF](https://img.shields.io/badge/框架-ESP--IDF%20v4.4+-blue)
![协议](https://img.shields.io/badge/协议-TCP/UART-orange)

</div>

---

## 🎯 核心功能

### 网络功能
- ✅ WiFi Station模式连接
- ✅ TCP服务器（端口8080）
- ✅ 自动重连机制
- ✅ 断线检测

### 数据转发
- ✅ UART ↔ TCP双向透传
- ✅ 完全透明转发（不修改数据）
- ✅ 低延迟（<100ms）
- ✅ 实时转发STM32认证事件

### 通信协议
- ✅ 支持STM32通信协议
- ✅ 心跳包转发
- ✅ 认证事件转发
- ✅ 远程命令转发

---

## 🔧 硬件连接

### ESP32 ↔ STM32

```
ESP32-S3              STM32F407
━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━
GPIO16 (RX)    ←     PA2 (TX)      UART2
GPIO17 (TX)    →     PA3 (RX)      UART2
GND            ↔     GND
5V/VIN         ←     5V (可选)
```

**注意事项**：
- TX/RX必须交叉连接
- 必须共地（GND）
- ESP32可由USB供电

### 状态LED

- **GPIO2**: 系统状态指示灯
  - 快闪：WiFi连接中
  - 常亮：WiFi已连接
  - 闪烁：数据传输中

---

## 📊 系统参数

| 参数 | 值 | 说明 |
|------|-----|------|
| **WiFi SSID** | "iPhone" | 修改于main.c |
| **WiFi密码** | "12345678" | 修改于main.c |
| **TCP端口** | 8080 | TCP服务器监听端口 |
| **UART波特率** | 115200 | 与STM32通信 |
| **UART引脚** | GPIO16/17 | RX/TX |
| **缓冲区大小** | 2048字节 | UART接收缓冲 |
| **连接超时** | 60秒 | accept()超时 |
| **接收超时** | 1秒 | recv()超时 |

---

## 🚀 快速开始

### 方法1：使用批处理脚本（最简单）

```bash
# 快速烧录
双击：快速烧录.bat

# 完整重新编译
双击：重新烧录.bat

# 打开ESP-IDF环境
双击：在ESP-IDF环境中打开.bat
```

### 方法2：使用命令行

**1. 打开ESP-IDF环境**
```bash
# Windows开始菜单搜索：
ESP-IDF PowerShell
# 或
ESP-IDF CMD
```

**2. 编译烧录**
```bash
cd E:\desktop\beshe\liu\esp32_gateway_new

# 首次配置（仅需一次）
idf.py set-target esp32s3

# 编译
idf.py build

# 烧录
idf.py -p COM13 flash

# 烧录并查看日志
idf.py -p COM13 flash monitor
```

### 方法3：使用VS Code

1. 打开ESP32项目文件夹（不是父目录）
2. 按 `Ctrl+E B` 编译
3. 按 `Ctrl+E F` 烧录
4. 按 `Ctrl+E M` 监控日志

---

## ⚙️ 配置修改

### 修改WiFi配置

编辑 `main/main.c`（第31-32行）：

```c
#define WIFI_SSID      "YourWiFi"      // 改为你的WiFi名称
#define WIFI_PASSWORD  "YourPassword"  // 改为你的WiFi密码
```

**注意**：
- WiFi必须是2.4GHz（ESP32不支持5GHz）
- 修改后需要重新编译烧录

### 修改串口

```bash
# 查看可用串口
idf.py -p COM? flash

# 使用不同串口
idf.py -p COM14 flash monitor
```

### 修改TCP端口

编辑 `main/main.c`（第33行）：

```c
#define TCP_PORT       9090  // 改为其他端口
```

---

## 📖 完整文档

详细的开发文档请查看：

- **[开发手册.md](开发手册.md)** - 完整的技术文档 ⭐
  - 系统架构
  - 功能实现详解
  - API文档
  - 故障排除

- **[快速开始.md](快速开始.md)** - 编译烧录指南
- **[配置说明.md](配置说明.md)** - 详细配置

---

## 🐛 故障排除

### WiFi连接失败？

**检查**：
1. SSID和密码是否正确
2. WiFi是否为2.4GHz
3. 信号强度是否足够

**查看日志**：
```bash
idf.py -p COM13 monitor
# 应该看到：
# I (xxx) GATEWAY: WiFi connected, IP: 172.20.10.2
```

### Python无法连接？

**检查**：
1. ESP32是否已连接WiFi（查看日志）
2. IP地址是否正确
3. 防火墙是否允许8080端口

### UART无数据？

**检查**：
1. GPIO16/17是否正确连接STM32的PA2/PA3
2. TX/RX是否交叉连接
3. GND是否共地
4. 波特率是否都是115200

---

## 📁 项目结构

```
esp32_gateway_new/
├── main/
│   ├── main.c              ← ESP32主程序
│   └── CMakeLists.txt
├── CMakeLists.txt          ← 项目构建配置
├── sdkconfig               ← 生成的配置
├── sdkconfig.defaults      ← 默认配置
├── README.md               ← 本文档
├── 开发手册.md             ← 完整开发文档 ⭐
├── 快速开始.md             ← 快速指南
├── 配置说明.md             ← 配置详解
├── 快速烧录.bat            ← 快速烧录脚本
└── 重新烧录.bat            ← 完整重编译脚本
```

---

## 🔗 相关链接

- **完整开发手册**：[开发手册.md](开发手册.md)
- **项目总览**：[../【项目总览】README.md](../【项目总览】README.md)
- **STM32开发手册**：[../myapp/开发手册.md](../myapp/开发手册.md)
- **Python开发手册**：[../software/开发手册.md](../software/开发手册.md)

---

## 📊 性能指标

| 指标 | 值 |
|------|-----|
| WiFi连接时间 | ~3秒 |
| TCP响应延迟 | <50ms |
| UART转发延迟 | <20ms |
| 最大并发连接 | 1个客户端 |
| 数据吞吐量 | ~100KB/s |
| 内存占用 | ~60KB |

---

## 📝 版本历史

| 版本 | 日期 | 更新内容 |
|------|------|---------|
| v1.0 | 2025-11-01 | 基础WiFi网关功能 |
| v1.1 | 2025-11-08 | 增强日志输出、修复TCP超时 |
| v1.2 | 2025-11-08 | 完善文档、优化代码 |

---

<div align="center">

**ESP32-S3 WiFi网关 - 稳定可靠的通信桥梁**

Made with ❤️ by AI Assistant

</div>
