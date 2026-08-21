/**
 * @file    uart_protocol.h
 * @brief   STM32 与 ESP32 通信协议模块
 * @details 负责通过 UART2 与 ESP32 网关通信，发送认证事件、融合决策等
 * 
 * 协议格式（文本协议，以换行符分隔）：
 * 
 * STM32 → ESP32:
 *   - 认证事件: AUTH|类型|用户ID|结果|置信度|融合分数|决策\n
 *     示例: AUTH|FP|0|1|0.90|0.90|GRANT\n
 *   
 *   - 融合决策: DECISION|决策|融合分数\n
 *     示例: DECISION|GRANT|0.67\n
 *   
 *   - 心跳包: HEARTBEAT\n
 * 
 * ESP32 → STM32:
 *   - 远程开门: UNLOCK\n
 *   - 紧急锁定: LOCK\n
 *   - 重置融合: RESET_FUSION\n
 *   - 同步时间: SYNC_TIME|时间戳\n
 *   - 设置参数: SET_PARAM:参数名=值\n
 *   - 查询配置: GET_CONFIG\n
 *   - 添加用户: ADD_USER:user_id,name\n
 *   - 删除用户: DELETE_USER:user_id\n
 *   - 列出用户: LIST_USERS\n
 *   - 清空用户: CLEAR_USERS\n
 * 
 * @author  AI Assistant
 * @date    2025-10-30
 */

#ifndef UART_PROTOCOL_H
#define UART_PROTOCOL_H

#include "mydefine.h"
#include "usart.h"
#include "fusion_engine.h"  // 使用融合引擎的决策类型
#include <stdint.h>
#include <stdbool.h>

/* ========== 协议配置 ========== */

// 使用的 UART（与 ESP32 通信）
#define PROTOCOL_UART       huart2      // UART2（PA2/PA3）

// 发送缓冲区大小
#define PROTOCOL_TX_BUF_SIZE    256

// 接收缓冲区大小
#define PROTOCOL_RX_BUF_SIZE    128

// 心跳间隔（毫秒）
#define PROTOCOL_HEARTBEAT_INTERVAL   5000    // 5秒

/* ========== 认证类型定义 ========== */

typedef enum {
    AUTH_TYPE_FINGERPRINT = 0,  // 指纹
    AUTH_TYPE_NFC = 1,          // NFC
    AUTH_TYPE_PIN = 2           // PIN密码
} AuthType_t;

/* ========== 远程命令定义 ========== */

typedef enum {
    CMD_NONE = 0,           // 无命令
    CMD_UNLOCK = 1,         // 远程开门
    CMD_LOCK = 2,           // 紧急锁定
    CMD_RESET_FUSION = 3,   // 重置融合引擎
    CMD_SYNC_TIME = 4,      // 同步时间
    CMD_SET_PARAM = 5       // 设置参数
} RemoteCommand_t;

/* ========== 远程命令回调函数类型 ========== */

typedef void (*CommandCallback_t)(RemoteCommand_t cmd, const char* param);

/* ========== 公共函数声明 ========== */

/**
 * @brief  初始化通信协议模块
 * @param  cmd_callback: 远程命令回调函数（接收到命令时调用）
 * @retval None
 */
void Protocol_Init(CommandCallback_t cmd_callback);

/**
 * @brief  发送认证事件到 ESP32
 * @param  type: 认证类型（指纹/NFC/PIN）
 * @param  user_id: 用户ID
 * @param  result: 认证结果（1=成功, 0=失败）
 * @param  confidence: 置信度 [0.0, 1.0]
 * @param  fusion_score: 融合分数 [0.0, 1.0]
 * @param  decision: 融合决策（GRANT/DENY/NONE）
 * @retval None
 * 
 * @example
 *   // 指纹认证成功，置信度0.90，融合分数0.90，决策授权通过
 *   Protocol_SendAuthEvent(AUTH_TYPE_FINGERPRINT, 0, 1, 0.90f, 0.90f, DECISION_GRANT);
 */
void Protocol_SendAuthEvent(AuthType_t type, uint16_t user_id, uint8_t result, 
                           float confidence, float fusion_score, FusionDecision_t decision);

/**
 * @brief  发送融合决策结果到 ESP32
 * @param  decision: 融合决策（GRANT/DENY/NONE）
 * @param  fusion_score: 融合分数 [0.0, 1.0]
 * @retval None
 * 
 * @example
 *   // 融合决策：授权通过，分数67%
 *   Protocol_SendDecision(DECISION_GRANT, 0.67f);
 */
void Protocol_SendDecision(FusionDecision_t decision, float fusion_score);

/**
 * @brief  发送心跳包到 ESP32
 * @retval None
 * @note   应在定时任务中调用，建议5秒一次
 */
void Protocol_SendHeartbeat(void);

/**
 * @brief  协议处理任务（应在 FreeRTOS 任务中调用）
 * @retval None
 * @note   用于接收和解析 ESP32 发来的命令
 */
void Protocol_Task(void);

/**
 * @brief  获取最后一次心跳时间
 * @retval 心跳时间戳（ms）
 */
uint32_t Protocol_GetLastHeartbeat(void);

/* ========== 辅助函数（内部使用，也可外部调用） ========== */

/**
 * @brief  认证类型转字符串
 * @param  type: 认证类型
 * @retval 类型字符串（"FP"/"NFC"/"PIN"）
 */
const char* Protocol_AuthTypeToString(AuthType_t type);

/**
 * @brief  融合决策转字符串
 * @param  decision: 融合决策
 * @retval 决策字符串（"GRANT"/"DENY"/"NONE"）
 */
const char* Protocol_DecisionToString(FusionDecision_t decision);

#endif /* UART_PROTOCOL_H */
