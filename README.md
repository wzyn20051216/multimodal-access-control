# 多模态生物识别门禁系统

> Multimodal Biometric Access Control System — 基于 STM32F407 + ESP32-S3 + PyQt5 的智能门禁解决方案

<div align="center">

![MCU](https://img.shields.io/badge/MCU-STM32F407-blue)
![WiFi](https://img.shields.io/badge/WiFi-ESP32--S3-green)
![Host](https://img.shields.io/badge/Host-PyQt5%20%2F%20Python%203.9-yellow)
![Web](https://img.shields.io/badge/Web-ESP32%20HTTP%20%2B%20WebSocket-orange)
![Version](https://img.shields.io/badge/Version-v2.1-red)

</div>

一个完整的嵌入式门禁系统：**STM32F407** 作为主控制器，融合 **指纹 + NFC + PIN 密码** 三种认证模态进行加权决策；**ESP32-S3** 作为 WiFi 网关提供远程 Web 控制；**PyQt5 上位机** 负责本地实时监控、用户管理与数据统计。

---

## 系统架构

```
┌──────────────────────────────────────────────────────────────┐
│                        用户交互层                              │
│   指纹 (AS608) │ NFC 卡 (XH3650-A1) │ PIN 密码 (4x4键盘)     │
│                        OLED 显示 (SSD1306)                    │
└────────────────────────────┬─────────────────────────────────┘
                             │
┌────────────────────────────▼─────────────────────────────────┐
│                    STM32F407 主控制器                         │
│  · 多模态融合决策引擎（加权算法 + 60s 融合窗口）               │
│  · FreeRTOS 实时任务调度                                      │
│  · 用户管理 / 恢复出厂 / UART 通信协议                         │
└────────────────────────────┬─────────────────────────────────┘
                             │ UART2 @ 115200
┌────────────────────────────▼─────────────────────────────────┐
│                    ESP32-S3 WiFi 网关                         │
│  · WiFi Station 连接                                          │
│  · TCP 透传（端口 8080）+ Web 服务器 + WebSocket 实时日志      │
└──────────────┬───────────────────────────────┬───────────────┘
               │                               │
┌──────────────▼──────────────┐   ┌────────────▼───────────────┐
│      Python 上位机 (PyQt5)   │   │        Web 控制端           │
│  · 实时监控 / 远程控制        │   │  · 远程开门 / 紧急锁定      │
│  · 用户管理 / CSV 导入导出    │   │  · 实时状态 / 认证日志      │
│  · 数据统计 / SQLite 存储     │   │  · 融合参数在线调整          │
└─────────────────────────────┘   └────────────────────────────┘
```

## 核心特性

### 多模态融合认证

| 模态 | 硬件 | 权重 |
|------|------|------|
| 指纹 | AS608 光学指纹模块 (UART6, 57600bps) | 50% |
| NFC | XH3650-A1 读卡器 (UART3, 115200bps) | 35% |
| PIN | 4×4 矩阵键盘 (GPIO PE0–PE7) | 15% |

融合分数 = Σ(模态权重 × 置信度 × 结果) / Σ(有效模态权重)

- 分数 ≥ 45% 且用户 ID 一致 → 授权通过
- 分数 ≤ -30% → 拒绝访问
- 否则继续等待认证输入（60 秒融合窗口）

### 安全机制

- 用户 ID 一致性检查（防止混合攻击）
- 失败负向评分（防暴力破解）
- 自适应阈值决策
- 远程紧急锁定

### 远程控制（ESP32 网关）

- Web 服务器（HTTP 80）+ WebSocket 实时日志推送
- 远程开门 / 锁定 / 重启 / 同步时间
- WiFi 参数在线配置（SSID / 密码）
- 移动端响应式界面

## 仓库结构

```
door-access-system/
├── Core/                    # STM32 HAL 初始化 + FreeRTOS 任务（CubeMX 生成）
├── myapp/                   # STM32 应用层：融合引擎、指纹/NFC/PIN、菜单、OLED、协议
├── component/               # 硬件驱动：AS608、XH3650、u8g2、OLED、矩阵键盘、环形缓冲
├── Drivers/                 # STM32F4 HAL 驱动 + CMSIS
├── Middlewares/             # FreeRTOS 内核
├── MDK-ARM/                 # Keil MDK 工程（liu.uvprojx）
├── esp32_gateway_new/       # ESP32-S3 网关（ESP-IDF）：Web 服务器 + TCP 透传
├── web/                     # Web 控制端前端（index.html / style.css / app.js）
├── software/                # Python 上位机（PyQt5）：GUI、协议、数据库
├── docs/                    # 项目文档与硬件手册
└── liu.ioc                  # STM32CubeMX 配置文件
```

## 快速开始

### 1. 烧录 STM32 固件（Keil MDK）
1. 安装 Keil MDK v5.06+ 与 STM32F4 器件支持包
2. 打开 `MDK-ARM/liu.uvprojx`
3. 按 `F7` 编译，`F8` 下载（ST-Link）

### 2. 烧录 ESP32 网关（ESP-IDF）
```bash
cd esp32_gateway_new
# 首次使用先设置目标芯片
idf.py set-target esp32s3
idf.py build
idf.py -p COM13 flash monitor   # 修改为实际串口号
```
> ⚠️ 烧录前请修改 `esp32_gateway_new/main/main.c` 中的 `WIFI_SSID` / `WIFI_PASSWORD` 为你自己的 WiFi（2.4GHz）。

### 3. 启动 Python 上位机
```bash
cd software
pip install -r requirements.txt
python door_access_gui.py
```
Windows 下也可直接双击 `【双击我启动】.bat`。

### 4. 手机 Web 控制
ESP32 联网后，手机浏览器访问 `http://<ESP32的IP地址>/` 即可（需与 ESP32 同一局域网）。

## 硬件连接

```
STM32F407VET6
├── UART1: 调试串口   (PB6/PB7, 115200)
├── UART2: ESP32 通信 (PA2/PA3, 115200)   ↔ ESP32-S3 GPIO16/17
├── UART3: XH3650 NFC (PC10/PC11, 115200)
├── UART6: AS608 指纹 (PC6/PC7, 57600)
├── I2C2:  SSD1306 OLED (PB10/PB11, 400kHz)
└── GPIO:  4×4 矩阵键盘 (PE0–PE7)
```

## FreeRTOS 任务

| 任务 | 优先级 | 栈 | 周期 | 功能 |
|------|--------|-----|------|------|
| Task_UI | Realtime | 2KB | 10ms | OLED 显示刷新 |
| Task_Fusion | High | 2KB | 500ms | 融合决策 |
| Task_PIN | AboveNormal | 3KB | 10ms | 按键扫描 |
| Task_Fingerprint | Normal | 2KB | 50ms | 指纹识别 |
| Task_NFC | BelowNormal | 2KB | 50ms | NFC 读卡 |

## 文档索引

| 文档 | 说明 |
|------|------|
| [docs/项目总览.md](docs/项目总览.md) | 完整项目总览与开发指南 |
| [myapp/开发手册.md](myapp/开发手册.md) | STM32 开发手册 |
| [esp32_gateway_new/开发手册.md](esp32_gateway_new/开发手册.md) | ESP32 网关开发手册 |
| [software/开发手册.md](software/开发手册.md) | Python 上位机开发手册 |
| [myapp/uart_protocol_README.md](myapp/uart_protocol_README.md) | UART 通信协议 |
| [docs/串口配置命令说明.md](docs/串口配置命令说明.md) | 串口配置与远程控制命令 |
| [docs/状态机设计指南.md](docs/状态机设计指南.md) | 状态机设计参考 |
| [docs/hardware-manuals/](docs/hardware-manuals/) | 指纹 / NFC 模块硬件手册 |

## 开发环境

- **IDE**: Keil MDK v5.06+（ARM Compiler 5）、VS Code（ESP-IDF 扩展）
- **嵌入式**: STM32CubeMX v6.0+、ESP-IDF v4.4+
- **调试器**: ST-Link V2、USB-JTAG-Serial（ESP32-S3）
- **上位机**: Python 3.9 + PyQt5（见 `software/requirements.txt`）

## License

[MIT](LICENSE) © 2025 wzyn20051216
