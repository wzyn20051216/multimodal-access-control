/**
 * @file    user_manager.c
 * @brief   用户管理模块实现
 * @author  AI Assistant
 * @date    2025-11-08
 */

#include "user_manager.h"
#include "string.h"
#include "stdio.h"

/* ========== 私有变量 ========== */

// 用户数组（静态分配）
static UserInfo_t g_users[USER_MAX_COUNT];

// 当前有效用户数量
static uint16_t g_user_count = 0;

/* ========== 公共函数实现 ========== */

/**
 * @brief  初始化用户管理模块
 */
void UserManager_Init(void)
{
    // 清空所有用户
    memset(g_users, 0, sizeof(g_users));
    g_user_count = 0;
    
    // 可以添加一些默认用户（可选）
    // UserManager_AddUser(0, "Admin");
}

/**
 * @brief  添加用户
 */
bool UserManager_AddUser(uint16_t user_id, const char* name)
{
    // 检查参数
    if (name == NULL || strlen(name) == 0) {
        return false;
    }
    
    // 检查用户是否已存在
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            return false;  // 用户ID已存在
        }
    }
    
    // 查找空闲位置
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (!g_users[i].valid) {
            // 找到空位，添加用户
            g_users[i].user_id = user_id;
            strncpy(g_users[i].name, name, USER_NAME_MAX_LEN - 1);
            g_users[i].name[USER_NAME_MAX_LEN - 1] = '\0';  // 确保字符串结束
            g_users[i].fingerprint_count = 0;
            g_users[i].nfc_count = 0;
            g_users[i].pin_set = false;
            g_users[i].valid = true;
            
            g_user_count++;
            return true;
        }
    }
    
    // 用户数组已满
    return false;
}

/**
 * @brief  删除用户
 */
bool UserManager_DeleteUser(uint16_t user_id)
{
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            // 找到用户，标记为无效
            g_users[i].valid = false;
            g_user_count--;
            return true;
        }
    }
    
    // 用户不存在
    return false;
}

/**
 * @brief  查找用户
 */
const UserInfo_t* UserManager_FindUser(uint16_t user_id)
{
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            return &g_users[i];
        }
    }
    
    // 用户不存在
    return NULL;
}

/**
 * @brief  更新用户名称
 */
bool UserManager_UpdateName(uint16_t user_id, const char* name)
{
    if (name == NULL) {
        return false;
    }
    
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            strncpy(g_users[i].name, name, USER_NAME_MAX_LEN - 1);
            g_users[i].name[USER_NAME_MAX_LEN - 1] = '\0';
            return true;
        }
    }
    
    return false;
}

/**
 * @brief  更新用户指纹数量
 */
bool UserManager_UpdateFingerprint(uint16_t user_id, uint8_t count)
{
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            g_users[i].fingerprint_count = count;
            return true;
        }
    }
    
    return false;
}

/**
 * @brief  更新用户NFC卡数量
 */
bool UserManager_UpdateNFC(uint16_t user_id, uint8_t count)
{
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            g_users[i].nfc_count = count;
            return true;
        }
    }
    
    return false;
}

/**
 * @brief  更新用户PIN状态
 */
bool UserManager_UpdatePIN(uint16_t user_id, bool has_pin)
{
    for (uint16_t i = 0; i < USER_MAX_COUNT; i++) {
        if (g_users[i].valid && g_users[i].user_id == user_id) {
            g_users[i].pin_set = has_pin;
            return true;
        }
    }
    
    return false;
}

/**
 * @brief  获取用户总数
 */
uint16_t UserManager_GetUserCount(void)
{
    return g_user_count;
}

/**
 * @brief  清空所有用户
 */
void UserManager_ClearAll(void)
{
    memset(g_users, 0, sizeof(g_users));
    g_user_count = 0;
}

/**
 * @brief  获取用户列表（调试用）
 */
void UserManager_PrintList(char* buffer, uint16_t size)
{
    if (buffer == NULL || size == 0) {
        return;
    }
    
    int offset = 0;
    offset += snprintf(buffer + offset, size - offset, 
                      "========== User List ==========\r\n");
    offset += snprintf(buffer + offset, size - offset,
                      "Total users: %u\r\n", g_user_count);
    offset += snprintf(buffer + offset, size - offset,
                      "--------------------------------\r\n");
    
    if (g_user_count == 0) {
        offset += snprintf(buffer + offset, size - offset,
                          "(No users)\r\n");
    } else {
        for (uint16_t i = 0; i < USER_MAX_COUNT && offset < size - 1; i++) {
            if (g_users[i].valid) {
                offset += snprintf(buffer + offset, size - offset,
                                  "ID:%u | %s | FP:%u NFC:%u PIN:%s\r\n",
                                  g_users[i].user_id,
                                  g_users[i].name,
                                  g_users[i].fingerprint_count,
                                  g_users[i].nfc_count,
                                  g_users[i].pin_set ? "YES" : "NO");
            }
        }
    }
    
    offset += snprintf(buffer + offset, size - offset,
                      "================================\r\n");
}

