/**
 * @file    user_manager.h
 * @brief   用户管理模块 - 管理注册用户信息
 * @details 存储用户ID、姓名等基本信息，用于认证时的用户识别
 * @author  AI Assistant
 * @date    2025-11-08
 */

#ifndef USER_MANAGER_H
#define USER_MANAGER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

/* ========== 配置参数 ========== */

#define USER_MAX_COUNT          100     // 最多支持100个用户
#define USER_NAME_MAX_LEN       32      // 用户名最大长度

/* ========== 数据结构 ========== */

/**
 * @brief 用户信息结构体
 */
typedef struct {
    uint16_t user_id;                   // 用户ID
    char name[USER_NAME_MAX_LEN];       // 用户姓名
    uint8_t fingerprint_count;          // 已录入的指纹数量
    uint8_t nfc_count;                  // 已录入的NFC卡数量
    bool pin_set;                       // 是否设置了PIN码
    bool valid;                         // 用户是否有效（用于删除标记）
} UserInfo_t;

/* ========== 公共函数声明 ========== */

/**
 * @brief  初始化用户管理模块
 * @retval None
 */
void UserManager_Init(void);

/**
 * @brief  添加用户
 * @param  user_id: 用户ID
 * @param  name: 用户姓名
 * @retval true=成功, false=失败（用户已存在或已满）
 */
bool UserManager_AddUser(uint16_t user_id, const char* name);

/**
 * @brief  删除用户
 * @param  user_id: 用户ID
 * @retval true=成功, false=失败（用户不存在）
 */
bool UserManager_DeleteUser(uint16_t user_id);

/**
 * @brief  查找用户
 * @param  user_id: 用户ID
 * @retval 用户信息指针，NULL=不存在
 */
const UserInfo_t* UserManager_FindUser(uint16_t user_id);

/**
 * @brief  更新用户名称
 * @param  user_id: 用户ID
 * @param  name: 新的用户姓名
 * @retval true=成功, false=失败（用户不存在）
 */
bool UserManager_UpdateName(uint16_t user_id, const char* name);

/**
 * @brief  更新用户指纹数量
 * @param  user_id: 用户ID
 * @param  count: 指纹数量
 * @retval true=成功, false=失败（用户不存在）
 */
bool UserManager_UpdateFingerprint(uint16_t user_id, uint8_t count);

/**
 * @brief  更新用户NFC卡数量
 * @param  user_id: 用户ID
 * @param  count: NFC卡数量
 * @retval true=成功, false=失败（用户不存在）
 */
bool UserManager_UpdateNFC(uint16_t user_id, uint8_t count);

/**
 * @brief  更新用户PIN状态
 * @param  user_id: 用户ID
 * @param  has_pin: 是否设置了PIN
 * @retval true=成功, false=失败（用户不存在）
 */
bool UserManager_UpdatePIN(uint16_t user_id, bool has_pin);

/**
 * @brief  获取用户总数
 * @retval 有效用户数量
 */
uint16_t UserManager_GetUserCount(void);

/**
 * @brief  清空所有用户
 * @retval None
 */
void UserManager_ClearAll(void);

/**
 * @brief  获取用户列表（调试用）
 * @param  buffer: 输出缓冲区
 * @param  size: 缓冲区大小
 * @retval None
 */
void UserManager_PrintList(char* buffer, uint16_t size);

#ifdef __cplusplus
}
#endif

#endif /* USER_MANAGER_H */

