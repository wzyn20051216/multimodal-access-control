# 多模态生物识别门禁系统

> Multimodal Biometric Access Control System
> 一套可以真正跑起来的嵌入式门禁方案：**STM32F407 主控 + ESP32-S3 WiFi 网关 + PyQt5 上位机 + 手机 Web 控制**。

<div align="center">

![MCU](https://img.shields.io/badge/MCU-STM32F407-blue)
![WiFi](https://img.shields.io/badge/WiFi-ESP32--S3-green)
![Host](https://img.shields.io/badge/Host-PyQt5%20%2F%20Python%203.9-yellow)
![Web](https://img.shields.io/badge/Web-ESP32%20HTTP%20%2B%20WebSocket-orange)
![License](https://img.shields.io/badge/License-MIT-lightgrey)

</div>

---

## 1. 这个项目是做什么的？

这是一套**多模态智能门禁系统**。传统门禁只用一种方式（例如只刷卡、只按指纹），而本项目把三种方式组合起来，由 STM32 计算一个**融合分数**来决定是否开门：

- 👆 **指纹识别**：AS608 光学指纹模块
- 💳 **NFC 刷卡**：XH3650-A1 读卡器
- 🔢 **PIN 密码**：4×4 矩阵键盘
- 📺 **OLED 显示**：SSD1306 实时显示状态和菜单

认证成功后，结果可以通过 **ESP32-S3 WiFi 网关** 发送到电脑上的 **PyQt5 上位机**，也可以用**手机浏览器**远程开门、紧急锁定、查看日志。

---

## 2. 系统由哪几部分组成？

| 部分 | 硬件 / 软件 | 作用 |
|------|-------------|------|
| 主控制器 | STM32F407VET6 | 采集指纹/NFC/PIN，运行融合决策，控制门锁 |
| WiFi 网关 | ESP32-S3 | 连接 WiFi，把 STM32 数据转发到上位机，并提供网页控制 |
| 上位机 | Python 3.9 + PyQt5 | 实时监控、远程控制、用户管理、数据统计 |
| Web 控制端 | 浏览器（手机/电脑） | 远程开门、紧急锁定、查看实时日志 |
| 外设 | AS608 / XH3650 / SSD1306 / 矩阵键盘 | 三种认证输入 + 本地显示 |

---

## 3. 硬件清单（BOM）

| 模块 | 型号 / 规格 | 数量 | 说明 |
|------|-------------|------|------|
| STM32 开发板 | STM32F407VET6 核心板 | 1 | 主控制器 |
| WiFi 开发板 | ESP32-S3 DevKit | 1 | 网关 |
| 指纹模块 | AS608 光学指纹 | 1 | UART 通信 |
| NFC 读卡器 | XH3650-A1 高频读写器 | 1 | UART 通信，支持 13.56MHz 卡片 |
| OLED 屏 | SSD1306 128×64，I2C | 1 | 菜单与状态显示 |
| 矩阵键盘 | 4×4 薄膜/机械键盘 | 1 | 数字输入 + 方向键 |
| 调试器 | ST-Link V2 | 1 | 烧录/调试 STM32 |
| 其他 | 杜邦线、5V 电源、NFC 测试卡 | 若干 | 连接与测试 |

> 模块的详细使用手册见 [`docs/hardware-manuals/`](docs/hardware-manuals/)。

---

## 4. 接线方式

### 4.1 STM32F407 外设接线

| STM32 引脚 | 外设 | 连接对象 | 备注 |
|------------|------|----------|------|
| PA2 (TX) / PA3 (RX) | UART2 | ESP32 GPIO16 / GPIO17 | 115200bps，TX/RX 交叉 |
| PC10 (TX) / PC11 (RX) | UART3 | XH3650-A1 NFC 读卡器 | 115200bps |
| PC6 (TX) / PC7 (RX) | UART6 | AS608 指纹模块 | 57600bps |
| PB10 / PB11 | I2C2 | SSD1306 OLED 屏 | 400kHz |
| PE0–PE7 | GPIO | 4×4 矩阵键盘 | 4 行 + 4 列 |
| PB6 / PB7 | UART1 | USB 转串口（调试） | 115200bps，可选 |

### 4.2 ESP32 ↔ STM32 接线

| ESP32-S3 | 方向 | STM32F407 | 说明 |
|----------|------|-----------|------|
| GPIO16 (RX) | ← | PA2 (TX) | STM32 发送 → ESP32 接收 |
| GPIO17 (TX) | → | PA3 (RX) | ESP32 发送 → STM32 接收 |
| GND | ↔ | GND | 必须共地 |
| 5V / VIN | ← | 5V | 可选，也可由 USB 供电 |

---

## 5. 认证融合算法（简单版）

三种认证方式不是简单的“三选一”，而是按权重加权计算：

| 认证方式 | 权重 | 原因 |
|----------|------|------|
| 指纹 | 50% | 生物特征，最难伪造 |
| NFC 卡 | 30% | 物理凭证，可能丢失 |
| PIN 密码 | 20% | 知识因素，作为辅助 |

```text
融合分数 = Σ(模态权重 × 置信度 × 认证结果) / Σ(有效模态权重)
```

判断规则：

- 融合分数 **≥ 45%** 且用户 ID 一致 → ✅ 授权通过（开门）
- 融合分数 **≤ -30%** → ❌ 拒绝访问
- 其余情况 → ⏳ 继续等待输入，最长等待 **60 秒**

举例：一次低质量指纹（置信度 23%）+ 一次正常 NFC（95%）→ 分数约 53%，直接开门。

---

## 6. 快速开始（四步跑起来）

### 第 0 步：准备开发环境

| 工具 | 版本要求 | 用途 |
|------|----------|------|
| Keil MDK | v5.06 及以上 | 编译烧录 STM32 |
| STM32F4 器件支持包 | Keil 内置 Pack 安装 | STM32F407 支持 |
| ESP-IDF | v4.4 及以上 | 编译烧录 ESP32-S3 |
| Python | 3.9（建议） | 运行上位机 |
| ST-Link V2 | 硬件 | STM32 下载/调试 |

### 第 1 步：烧录 STM32 固件

1. 用 Keil 打开 `MDK-ARM/liu.uvprojx`。
2. 确认已安装 STM32F4 器件支持包（Pack）。
3. 按 `F7` 编译，确认 0 Error。
4. 用 ST-Link 连接开发板，按 `F8` 下载。

### 第 2 步：烧录 ESP32 网关

先修改 WiFi 名称和密码：打开 `esp32_gateway_new/main/main.c`，修改这两行：

```c
#define WIFI_SSID_DEFAULT      "iPhone"        // 改成你的 WiFi 名称（2.4GHz）
#define WIFI_PASSWORD_DEFAULT  "12345678"      // 改成你的 WiFi 密码
```

然后在 ESP-IDF 终端中执行：

```bash
cd esp32_gateway_new
idf.py set-target esp32s3     # 首次使用执行一次
idf.py build
idf.py -p COM13 flash monitor  # 把 COM13 换成你的实际串口号
```

烧录后，串口日志里会出现 `WiFi connected, IP: x.x.x.x`，把这个 IP 记下来。

### 第 3 步：启动 Python 上位机

```bash
cd software
pip install -r requirements.txt
python door_access_gui.py
```

> 如果 ESP32 的 IP 不是默认值，请先编辑 `software/config.ini`，把 `esp32_ip` 改成上一步串口日志里看到的 IP。

### 第 4 步：手机浏览器控制

1. 让手机连到**和 ESP32 同一个 WiFi**。
2. 浏览器打开：`http://<ESP32的IP地址>/`。
3. 页面上可以直接：🔓 开门、🔒 紧急锁定、🔄 重置融合引擎、⏰ 同步时间、调整融合阈值、查看实时日志。

---

## 7. 首次使用设备：录入指纹 / NFC / 修改密码

设备刚烧录时**没有录入任何指纹和卡片**，需要先录入。默认 PIN 密码是 `111111`。

### 按键说明（4×4 键盘）

```text
 1   2   3   A(上)
 4   5   6   B(下)
 7   8   9   C(左)
 *(返回)  0  #(确认)  D(右)
```

### 7.1 录入指纹

1. 在主页按 `#`（确认键）进入主菜单。
2. 选择 **指纹解锁** → **录入指纹**。
3. 系统会要求输入 PIN，输入默认密码 `111111`。
4. 按屏幕提示把手指放到 AS608 传感器上，重复几次即可。

### 7.2 录入 NFC 卡

1. 主页按 `#` 进入主菜单。
2. 选择 **NFC解锁** → **录入NFC卡**。
3. 输入默认密码 `111111`。
4. 把卡靠近 XH3650 读卡器，听到提示即录入成功。

### 7.3 修改 PIN 密码

1. 主页按 `#` 进入主菜单。
2. 选择 **PIN解锁** → **修改密码**。
3. 输入旧密码 → 输入新密码 → 再次确认新密码。

### 7.4 恢复出厂设置

如果忘记密码或想清空数据：主页按 `#` → **恢复出厂设置** → 确认。恢复后 PIN 回到 `111111`，已录入的指纹/NFC 数据会被清除。

---

## 8. 目录结构

```text
multimodal-access-control/
├── Core/                 # STM32 HAL 初始化 + FreeRTOS 任务（CubeMX 生成）
├── myapp/                # STM32 应用层：融合引擎、指纹/NFC/PIN、菜单、OLED、协议
├── component/            # 硬件驱动：AS608、XH3650、u8g2、OLED、矩阵键盘、环形缓冲
├── Drivers/              # STM32F4 HAL 驱动 + CMSIS
├── Middlewares/          # FreeRTOS 内核
├── MDK-ARM/              # Keil MDK 工程文件（liu.uvprojx）
├── esp32_gateway_new/    # ESP32-S3 网关（ESP-IDF）：WiFi、TCP 透传、内置网页
├── web/                  # 独立 Web 前端原型（index.html / style.css / app.js）
├── software/             # Python 上位机（PyQt5）：GUI、通信协议、数据库
├── docs/                 # 项目文档 + 硬件手册
├── liu.ioc               # STM32CubeMX 配置文件
├── README.md             # 本文档
└── LICENSE               # MIT 开源协议
```

---

## 9. 通信与远程控制命令

### 9.1 数据链路

```text
STM32 ←UART2(115200)→ ESP32-S3 ←WiFi→ PyQt5 上位机 / 手机浏览器
```

### 9.2 ESP32 专属命令

| 命令 | 作用 |
|------|------|
| `SET_WIFI:ssid,password` | 在线修改 WiFi 并保存到 NVS |
| `GET_WIFI` | 查询当前 WiFi 配置 |
| `ESP_REBOOT` | 重启 ESP32 |
| `GET_ESP_STATUS` | 查询 ESP32 状态 |
| `ESP_FACTORY_RESET` | 恢复 ESP32 出厂配置 |

### 9.3 HTTP 接口（ESP32 内置网页）

| 接口 | 方法 | 作用 |
|------|------|------|
| `/` | GET | 内置网页控制界面 |
| `/api/status` | GET | 系统状态 |
| `/api/unlock` | POST | 远程开门 |
| `/api/lock` | POST | 紧急锁定 |
| `/api/reset-fusion` | POST | 重置融合引擎 |
| `/api/reboot` | POST | 重启 ESP32 |
| `/api/wifi` | GET/POST | 查询/修改 WiFi |
| `/api/factory-reset` | POST | 恢复出厂设置 |
| `/ws` | WebSocket | 实时日志推送 |

---

## 10. 常见问题（FAQ）

### 手机打不开控制网页？
1. 确认手机和 ESP32 在**同一个 WiFi**。
2. 看 ESP32 串口日志里的 IP，用 `http://IP/` 访问（不是 `8080`，内置网页端口是 **80**）。
3. 检查路由器是否开启了 AP 隔离（手机和 ESP32 无法互访）。

### 上位机连不上 ESP32？
1. 打开 `software/config.ini`，确认 `esp32_ip` 和串口日志里的 IP 一致。
2. 确认端口是 `8080`。
3. 检查电脑防火墙是否放行 8080 端口。

### ESP32 连不上 WiFi？
1. 本项目 ESP32 只支持 **2.4GHz WiFi**，不支持 5GHz。
2. 修改 `main.c` 里的 `WIFI_SSID_DEFAULT` 和 `WIFI_PASSWORD_DEFAULT` 后**重新编译烧录**。
3. 检查密码是否正确，SSID 不要有多余空格。

### 忘记 PIN 密码怎么办？
在主页按 `#` 进入菜单，选择 **恢复出厂设置**。恢复后 PIN 回到 `111111`，但指纹/NFC 数据也会清空。

### STM32 编译报错？
1. 确认 Keil 已安装 **STM32F4 器件支持包**。
2. 确认编译器为 ARM Compiler v5（项目配置里已设置）。
3. 如提示找不到头文件，检查工程里是否包含 `Core/Inc`、`myapp`、`component`、`Drivers`、`Middlewares` 的路径。

---

## 11. 文档索引

| 文档 | 内容 |
|------|------|
| [docs/项目总览.md](docs/项目总览.md) | 完整项目总览 |
| [myapp/开发手册.md](myapp/开发手册.md) | STM32 详细开发手册 |
| [esp32_gateway_new/开发手册.md](esp32_gateway_new/开发手册.md) | ESP32 网关开发手册 |
| [software/开发手册.md](software/开发手册.md) | Python 上位机开发手册 |
| [myapp/uart_protocol_README.md](myapp/uart_protocol_README.md) | UART 通信协议 |
| [docs/串口配置命令说明.md](docs/串口配置命令说明.md) | 串口配置与远程命令 |
| [docs/状态机设计指南.md](docs/状态机设计指南.md) | 状态机设计参考 |
| [docs/hardware-manuals/](docs/hardware-manuals/) | 指纹/NFC 模块硬件手册 |

---

## 12. 开源协议

本项目使用 [MIT License](LICENSE)。你可以自由使用、修改和分发，但需保留版权声明。

