/**
 * @file    uart_protocol.c
 * @brief   STM32 与 ESP32 通信协议模块实现
 * @author  AI Assistant
 * @date    2025-10-30
 */

#include "uart_protocol.h"
#include "uart_config.h"  // 【新增】配置模块
#include "user_manager.h" // 【新增】用户管理模块
#include "usart_app.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"

/* ========== 私有变量 ========== */

// 发送缓冲区
static char g_tx_buffer[PROTOCOL_TX_BUF_SIZE];

// 接收缓冲区
static char g_rx_buffer[PROTOCOL_RX_BUF_SIZE];

// 心跳计时器
static uint32_t g_last_heartbeat = 0;

// 远程命令回调函数
static CommandCallback_t g_cmd_callback = NULL;

/* ========== 私有函数声明 ========== */

static void Protocol_SendRaw(const char* data);
static void Protocol_ProcessReceivedData(void);
static void Protocol_ParseCommand(const char* line);

/* ========== 公共函数实现 ========== */

/**
 * @brief  初始化通信协议模块
 */
void Protocol_Init(CommandCallback_t cmd_callback)
{
    g_cmd_callback = cmd_callback;
    g_last_heartbeat = HAL_GetTick();
    
    // 初始化用户管理模块
    UserManager_Init();
    
    // 打印初始化信息
    my_printf(&huart1, "[PROTOCOL] Init OK, UART2 -> ESP32\r\n");
    my_printf(&huart1, "[USER] User manager initialized\r\n");
}

/**
 * @brief  发送认证事件到 ESP32
 */
void Protocol_SendAuthEvent(AuthType_t type, uint16_t user_id, uint8_t result, 
                           float confidence, float fusion_score, FusionDecision_t decision)
{
    // 格式: AUTH|类型|用户ID|结果|置信度|融合分数|决策\n
    // 示例: AUTH|FP|0|1|0.90|0.90|GRANT\n
    
    const char* type_str = Protocol_AuthTypeToString(type);
    const char* decision_str = Protocol_DecisionToString(decision);
    
    snprintf(g_tx_buffer, sizeof(g_tx_buffer),
             "AUTH|%s|%u|%u|%.2f|%.2f|%s\n",
             type_str, user_id, result, confidence, fusion_score, decision_str);
    
    Protocol_SendRaw(g_tx_buffer);
    
    // 调试日志（可选，避免过多日志）
    // my_printf(&huart1, "[PROTOCOL] → %s", g_tx_buffer);
}

/**
 * @brief  发送融合决策结果到 ESP32
 */
void Protocol_SendDecision(FusionDecision_t decision, float fusion_score)
{
    // 格式: DECISION|决策|融合分数\n
    // 示例: DECISION|GRANT|0.67\n
    
    const char* decision_str = Protocol_DecisionToString(decision);
    
    snprintf(g_tx_buffer, sizeof(g_tx_buffer),
             "DECISION|%s|%.2f\n",
             decision_str, fusion_score);
    
    Protocol_SendRaw(g_tx_buffer);
    
    // 调试日志
    my_printf(&huart1, "[PROTOCOL] -> Decision: %s (%.0f%%)\r\n", 
              decision_str, fusion_score * 100.0f);
}

/**
 * @brief  发送心跳包到 ESP32
 */
void Protocol_SendHeartbeat(void)
{
    Protocol_SendRaw("HEARTBEAT\n");
    g_last_heartbeat = HAL_GetTick();
    
    // 心跳日志（可选，避免刷屏）
    // my_printf(&huart1, "[PROTOCOL] → Heartbeat\r\n");
}

/**
 * @brief  协议处理任务（应在 FreeRTOS 任务中调用）
 */
void Protocol_Task(void)
{
    // 自动发送心跳
    if ((HAL_GetTick() - g_last_heartbeat) >= PROTOCOL_HEARTBEAT_INTERVAL) {
        Protocol_SendHeartbeat();
    }
    
    // 接收并处理命令（如果有的话）
    Protocol_ProcessReceivedData();
}

/**
 * @brief  获取最后一次心跳时间
 */
uint32_t Protocol_GetLastHeartbeat(void)
{
    return g_last_heartbeat;
}

/**
 * @brief  认证类型转字符串
 */
const char* Protocol_AuthTypeToString(AuthType_t type)
{
    switch (type) {
        case AUTH_TYPE_FINGERPRINT: return "FP";
        case AUTH_TYPE_NFC:         return "NFC";
        case AUTH_TYPE_PIN:         return "PIN";
        default:                    return "UNKNOWN";
    }
}

/**
 * @brief  融合决策转字符串
 */
const char* Protocol_DecisionToString(FusionDecision_t decision)
{
    switch (decision) {
        case DECISION_GRANT: return "GRANT";
        case DECISION_DENY:  return "DENY";
        case DECISION_NONE:  return "NONE";
        default:             return "UNKNOWN";
    }
}

/* ========== 私有函数实现 ========== */

/**
 * @brief  底层发送函数（通过 UART2）
 */
static void Protocol_SendRaw(const char* data)
{
    // 使用 UART2 发送到 ESP32
    HAL_UART_Transmit(&PROTOCOL_UART, (uint8_t*)data, strlen(data), 100);
    
    // 调试：同时在UART1输出（确认数据格式）
    extern UART_HandleTypeDef huart1;
    my_printf(&huart1, "[PROTOCOL] Sending: %s", data);
}

/**
 * @brief  接收并处理 ESP32 发来的数据
 */
static void Protocol_ProcessReceivedData(void)
{
    // 从 UART2 环形缓冲区读取数据
    uint16_t len = uart2_get_data((uint8_t*)g_rx_buffer, sizeof(g_rx_buffer) - 1);
    if (len > 0) {
        g_rx_buffer[len] = '\0';  // 添加字符串结束符
        
        // 调试：打印收到的原始数据
        my_printf(&huart1, "[PROTOCOL] RX (%d bytes): %s\r\n", len, g_rx_buffer);
        
        // 按行解析（以 \n 分隔）
        char* line = strtok(g_rx_buffer, "\n");
        while (line != NULL) {
            Protocol_ParseCommand(line);
            line = strtok(NULL, "\n");
        }
    }
}

/**
 * @brief  解析并执行远程命令
 */
static void Protocol_ParseCommand(const char* line)
{
    if (line == NULL || strlen(line) == 0) {
        return;
    }
    
    // 移除可能的 \r
    char cmd_line[PROTOCOL_RX_BUF_SIZE];
    strncpy(cmd_line, line, sizeof(cmd_line) - 1);
    cmd_line[sizeof(cmd_line) - 1] = '\0';
    
    // 移除末尾的 \r
    size_t len = strlen(cmd_line);
    if (len > 0 && cmd_line[len - 1] == '\r') {
        cmd_line[len - 1] = '\0';
    }
    
    // 解析命令
    RemoteCommand_t cmd = CMD_NONE;
    const char* param = NULL;
    
    if (strcmp(cmd_line, "UNLOCK") == 0) {
        cmd = CMD_UNLOCK;
        my_printf(&huart1, "[PROTOCOL] <- Remote UNLOCK\r\n");
        
    } else if (strcmp(cmd_line, "LOCK") == 0) {
        cmd = CMD_LOCK;
        my_printf(&huart1, "[PROTOCOL] <- Emergency LOCK\r\n");
        
    } else if (strcmp(cmd_line, "RESET_FUSION") == 0) {
        cmd = CMD_RESET_FUSION;
        my_printf(&huart1, "[PROTOCOL] <- Reset fusion\r\n");
        
    } else if (strncmp(cmd_line, "SYNC_TIME|", 10) == 0) {
        cmd = CMD_SYNC_TIME;
        param = cmd_line + 10;  // 时间戳
        my_printf(&huart1, "[PROTOCOL] <- Sync time: %s\r\n", param);
        
    } else if (strncmp(cmd_line, "SET_PARAM:", 10) == 0) {
        // 【修改】新格式：SET_PARAM:param_name=value
        char response[128];
        
        if (Config_ParseCommand(cmd_line, response, sizeof(response))) {
            // 参数设置成功
            Protocol_SendRaw("OK\r\n");
            Protocol_SendRaw(response);  // 发送详细反馈到上位机
            my_printf(&huart1, "[PROTOCOL] <- %s", response);
        } else {
            // 参数设置失败
            Protocol_SendRaw("ERROR\r\n");
            if (strlen(response) > 0) {
                Protocol_SendRaw(response);
                my_printf(&huart1, "[PROTOCOL] <- %s", response);
            }
        }
        return;  // 直接返回，不走回调
        
    } else if (strcmp(cmd_line, "GET_CONFIG") == 0) {
        // 【新增】查询当前配置
        char config_info[256];
        Config_PrintCurrent(config_info, sizeof(config_info));
        Protocol_SendRaw(config_info);
        my_printf(&huart1, "[PROTOCOL] <- Query config\r\n");
        return;  // 直接返回，不走回调
        
    } else if (strncmp(cmd_line, "ADD_USER:", 9) == 0) {
        // 【新增】添加用户: ADD_USER:user_id,name
        char response[128];
        const char* data = cmd_line + 9;
        
        // 解析参数 user_id,name
        char* comma = strchr(data, ',');
        if (comma != NULL) {
            uint16_t user_id = (uint16_t)atoi(data);
            const char* name = comma + 1;
            
            if (UserManager_AddUser(user_id, name)) {
                snprintf(response, sizeof(response), 
                        "OK: User %s (ID:%u) added\r\n", name, user_id);
                Protocol_SendRaw(response);
                my_printf(&huart1, "[USER] <- Add: %s (ID:%u)\r\n", name, user_id);
            } else {
                snprintf(response, sizeof(response), 
                        "ERROR: Add user failed (ID exists or full)\r\n");
                Protocol_SendRaw(response);
                my_printf(&huart1, "[USER] <- Add failed: ID:%u\r\n", user_id);
            }
        } else {
            Protocol_SendRaw("ERROR: Invalid format (should be user_id,name)\r\n");
        }
        return;
        
    } else if (strncmp(cmd_line, "DELETE_USER:", 12) == 0) {
        // 【新增】删除用户: DELETE_USER:user_id
        char response[128];
        uint16_t user_id = (uint16_t)atoi(cmd_line + 12);
        
        if (UserManager_DeleteUser(user_id)) {
            snprintf(response, sizeof(response), 
                    "OK: User ID:%u deleted\r\n", user_id);
            Protocol_SendRaw(response);
            my_printf(&huart1, "[USER] <- Delete: ID:%u\r\n", user_id);
        } else {
            snprintf(response, sizeof(response), 
                    "ERROR: Delete failed (user not found)\r\n");
            Protocol_SendRaw(response);
        }
        return;
        
    } else if (strcmp(cmd_line, "LIST_USERS") == 0) {
        // 【新增】列出所有用户
        char user_list[512];
        UserManager_PrintList(user_list, sizeof(user_list));
        Protocol_SendRaw(user_list);
        my_printf(&huart1, "[USER] <- List all users\r\n");
        return;
        
    } else if (strcmp(cmd_line, "CLEAR_USERS") == 0) {
        // 【新增】清空所有用户
        UserManager_ClearAll();
        Protocol_SendRaw("OK: All users cleared\r\n");
        my_printf(&huart1, "[USER] <- Clear all users\r\n");
        return;
        
    } else {
        my_printf(&huart1, "[PROTOCOL] <- Unknown: %s\r\n", cmd_line);
        return;
    }
    
    // 调用回调函数执行命令
    if (g_cmd_callback != NULL && cmd != CMD_NONE) {
        g_cmd_callback(cmd, param);
    }
}

