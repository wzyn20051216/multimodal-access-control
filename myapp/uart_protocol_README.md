# STM32 通信协议模块使用说明

## 📡 协议功能

STM32 与 ESP32/上位机之间通过 **UART2** 进行通信，实现：
- ✅ 发送认证事件（指纹/NFC/PIN）
- ✅ 发送融合决策结果
- ✅ 发送心跳包
- ✅ 接收远程命令（开门、锁定、重置等）

---

## 📋 协议格式

### STM32 → ESP32（发送）

#### 1. 认证事件
```
格式：AUTH|类型|用户ID|结果|置信度|融合分数|决策\n

示例：
AUTH|FP|0|1|0.90|0.90|GRANT\n      # 指纹认证成功，用户0，置信度90%，融合分数90%，决策授权
AUTH|NFC|1|1|0.95|0.67|GRANT\n     # NFC认证成功，用户1，置信度95%，融合分数67%
AUTH|PIN|0|1|1.00|0.23|NONE\n      # PIN认证成功，置信度100%，融合分数23%，继续认证

字段说明：
- 类型：FP(指纹) / NFC / PIN
- 用户ID：0-65535
- 结果：1=成功, 0=失败
- 置信度：0.00-1.00
- 融合分数：0.00-1.00
- 决策：GRANT(授权) / DENY(拒绝) / NONE(继续)
```

#### 2. 融合决策
```
格式：DECISION|决策|融合分数\n

示例：
DECISION|GRANT|0.67\n              # 授权通过，融合分数67%
DECISION|DENY|0.15\n               # 拒绝访问，融合分数15%
```

#### 3. 心跳包
```
格式：HEARTBEAT\n

说明：每5秒自动发送，保持连接
```

---

### ESP32 → STM32（接收）

#### 1. 远程开门
```
格式：UNLOCK\n

功能：控制门锁GPIO打开
```

#### 2. 紧急锁定
```
格式：LOCK\n

功能：锁定所有认证功能
```

#### 3. 重置融合引擎
```
格式：RESET_FUSION\n

功能：清空当前认证记录，重新开始
```

#### 4. 同步时间
```
格式：SYNC_TIME|时间戳\n

示例：SYNC_TIME|1698765432\n

功能：同步RTC时间（Unix时间戳）
```

#### 5. 设置参数
```
格式：SET_PARAM|参数名|值\n

示例：
SET_PARAM|THRESHOLD_GRANT|0.50\n    # 设置授权阈值为50%
SET_PARAM|WEIGHT_FP|0.60\n          # 设置指纹权重为60%

功能：动态调整融合参数
```

---

## 💻 代码集成

### 已自动完成的集成

1. **文件创建**
   - `myapp/uart_protocol.h` - 协议头文件
   - `myapp/uart_protocol.c` - 协议实现

2. **FreeRTOS集成**
   - `freertos.c` 中已添加头文件包含
   - `Task_Fusion` 中已初始化协议
   - `Task_Fusion` 中已调用 `Protocol_Task()`
   - 已添加远程命令回调函数 `Protocol_CommandHandler()`

3. **融合引擎集成**
   - `fusion_engine.c` 中已包含协议头文件
   - `FusionEngine_SubmitFingerprint()` 会自动发送认证事件
   - `FusionEngine_SubmitNFC()` 会自动发送认证事件
   - `FusionEngine_SubmitPIN()` 会自动发送认证事件
   - `Task_Fusion` 中融合决策后会自动发送决策结果

---

## 🧪 测试方法

### 方法1：使用串口助手

1. **连接 STM32 的 UART2**
   - PA2(TX) → USB转TTL的RX
   - PA3(RX) → USB转TTL的TX
   - GND → GND

2. **打开串口助手**
   - 波特率：115200
   - 数据位：8
   - 停止位：1
   - 校验：无

3. **观察输出**
   ```
   # 指纹认证时会看到：
   AUTH|FP|0|1|0.90|0.90|GRANT

   # NFC认证时会看到：
   AUTH|NFC|0|1|0.95|0.67|GRANT

   # 每5秒会看到：
   HEARTBEAT
   ```

4. **发送测试命令**
   ```
   发送：UNLOCK
   观察串口1输出：[REMOTE] Execute: UNLOCK

   发送：RESET_FUSION
   观察串口1输出：[REMOTE] Execute: RESET FUSION
   ```

---

### 方法2：使用 Python 测试工具

见 `software/protocol_test.py`（稍后创建）

---

## 🔧 配置说明

### 修改 UART 配置

在 `uart_protocol.h` 中：

```c
// 修改使用的 UART
#define PROTOCOL_UART       huart2      // 改为其他UART

// 修改心跳间隔
#define PROTOCOL_HEARTBEAT_INTERVAL   5000    // 改为其他值（毫秒）
```

### 添加新的远程命令

1. **在 `uart_protocol.h` 中定义命令枚举**
```c
typedef enum {
    CMD_NONE = 0,
    CMD_UNLOCK = 1,
    CMD_LOCK = 2,
    CMD_RESET_FUSION = 3,
    CMD_SYNC_TIME = 4,
    CMD_SET_PARAM = 5,
    CMD_YOUR_NEW_COMMAND = 6,  // ← 添加新命令
} RemoteCommand_t;
```

2. **在 `uart_protocol.c` 中添加解析逻辑**
```c
static void Protocol_ParseCommand(const char* line)
{
    // ... 现有代码 ...
    
    } else if (strcmp(cmd_line, "YOUR_COMMAND") == 0) {
        cmd = CMD_YOUR_NEW_COMMAND;
        my_printf(&huart1, "[PROTOCOL] ← Your command\r\n");
        
    } else {
        // ...
    }
}
```

3. **在 `freertos.c` 中添加处理逻辑**
```c
static void Protocol_CommandHandler(RemoteCommand_t cmd, const char* param)
{
    switch (cmd) {
        // ... 现有case ...
        
        case CMD_YOUR_NEW_COMMAND:
            my_printf(&huart1, "[REMOTE] Execute: YOUR COMMAND\r\n");
            // TODO: 实现你的功能
            break;
    }
}
```

---

## 📊 协议数据流

```
┌──────────────────────────────────────────────────────────────┐
│                  STM32 指纹门禁主控                           │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  指纹认证成功                                                 │
│     ↓                                                        │
│  FusionEngine_SubmitFingerprint()                           │
│     ↓                                                        │
│  Protocol_SendAuthEvent()                                   │
│     ↓                                                        │
│  UART2 TX → "AUTH|FP|0|1|0.90|0.90|GRANT\n"                │
│                                                              │
└──────────────────────────────────────────────────────────────┘
                           ↓
┌──────────────────────────────────────────────────────────────┐
│                    ESP32 WiFi网关                             │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  UART RX ← 接收 "AUTH|FP|0|1|0.90|0.90|GRANT\n"            │
│     ↓                                                        │
│  解析协议                                                     │
│     ↓                                                        │
│  TCP发送 → 转发到上位机                                      │
│     ↓                                                        │
│  MQTT发布 → 推送到手机                                       │
│                                                              │
└──────────────────────────────────────────────────────────────┘
                           ↓
┌──────────────────────────────────────────────────────────────┐
│                Python上位机 / 手机网页                        │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│  收到认证事件                                                 │
│     ↓                                                        │
│  解析数据：用户0指纹认证成功，融合分数90%，授权通过             │
│     ↓                                                        │
│  更新界面显示                                                 │
│  保存到数据库                                                 │
│  显示通知                                                     │
│                                                              │
└──────────────────────────────────────────────────────────────┘
```

---

## ⚠️ 注意事项

### 1. UART2 配置

确保 STM32CubeMX 中 UART2 已配置：
- 波特率：115200
- 数据位：8
- 停止位：1
- 校验：无
- 模式：异步模式

### 2. DMA 接收（可选）

如果需要接收ESP32的命令，建议配置UART2的DMA接收：
- 参考 `usart_app.c` 中 UART3 的配置
- 添加 `uart2_get_data()` 函数
- 在 `Protocol_ProcessReceivedData()` 中取消注释

### 3. 编译注意

确保 `uart_protocol.c` 已添加到 Keil 项目中：
- 右键项目 → 添加文件
- 选择 `myapp/uart_protocol.c`

---

## 🎯 使用示例

### 示例1：手动发送认证事件

```c
// 在任何地方调用
#include "uart_protocol.h"

// 发送指纹认证成功
Protocol_SendAuthEvent(AUTH_TYPE_FINGERPRINT, 0, 1, 0.90f, 0.90f, DECISION_GRANT);

// 发送NFC认证失败
Protocol_SendAuthEvent(AUTH_TYPE_NFC, 1, 0, 0.95f, -0.20f, DECISION_DENY);
```

### 示例2：手动发送融合决策

```c
// 发送授权通过
Protocol_SendDecision(DECISION_GRANT, 0.67f);

// 发送拒绝访问
Protocol_SendDecision(DECISION_DENY, -0.30f);
```

### 示例3：手动发送心跳

```c
// 发送心跳包
Protocol_SendHeartbeat();
```

---

## 📝 待ESP32到货后的工作

1. **ESP32 代码开发**
   - 接收 UART 数据
   - 解析协议格式
   - 转发到 TCP/MQTT

2. **Python 上位机对接**
   - 接收 TCP 数据
   - 解析协议
   - 更新界面

3. **手机网页对接**
   - 通过 MQTT 接收事件
   - 解析并显示

---

## 🐛 故障排除

### 问题1：串口无输出

**检查：**
- UART2 引脚连接是否正确
- 波特率是否匹配（115200）
- 是否调用了 `Protocol_Init()`

### 问题2：收不到远程命令

**检查：**
- UART2 是否配置了 DMA 接收
- `Protocol_ProcessReceivedData()` 中的代码是否取消注释
- 命令格式是否正确（需要换行符 `\n`）

### 问题3：编译错误

**检查：**
- `uart_protocol.c` 是否添加到项目
- 头文件路径是否正确
- 是否与现有代码冲突

---

## ✅ 集成检查清单

- [x] 创建 `uart_protocol.h` 和 `uart_protocol.c`
- [x] 在 `freertos.c` 中包含头文件
- [x] 在 `Task_Fusion` 中调用 `Protocol_Init()`
- [x] 在 `Task_Fusion` 中调用 `Protocol_Task()`
- [x] 在 `fusion_engine.c` 中包含头文件
- [x] 在认证提交函数中调用 `Protocol_SendAuthEvent()`
- [x] 在融合决策后调用 `Protocol_SendDecision()`
- [x] 添加远程命令回调函数
- [ ] 将 `uart_protocol.c` 添加到 Keil 项目
- [ ] 编译并烧录到 STM32
- [ ] 使用串口助手测试输出

---

**协议模块开发完成！等ESP32到货后即可对接测试！** ✅

