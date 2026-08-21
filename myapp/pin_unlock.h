#ifndef __PIN_UNLOCK_H__
#define __PIN_UNLOCK_H__

#include <stdint.h>
#include "u8g2.h"
#include "mydefine.h"
#define PIN_LENGTH  6  // PIN码固定长度（6位数字）

/* PIN解锁模式 */
typedef enum {
    PIN_MODE_UNLOCK,      // 解锁模式
    PIN_MODE_CHANGE,      // 修改密码模式
} PinMode_t;

/* PIN解锁状态 */
typedef enum {
    PIN_STATE_IDLE,              // 空闲
    
    // 解锁模式状态
    PIN_STATE_UNLOCK_INPUT,      // 输入密码解锁
    PIN_STATE_UNLOCK_SUCCESS,    // 解锁成功
    PIN_STATE_UNLOCK_FAILED,     // 解锁失败
    PIN_STATE_LOCKED,            // 锁定状态（失败5次）
    
    // 修改密码模式状态
    PIN_STATE_CHANGE_INPUT_OLD,  // 输入旧密码
    PIN_STATE_CHANGE_OLD_WRONG,  // 旧密码错误
    PIN_STATE_CHANGE_INPUT_NEW,  // 输入新密码
    PIN_STATE_CHANGE_INPUT_CONFIRM, // 确认新密码
    PIN_STATE_CHANGE_NOT_MATCH,  // 两次输入不一致
    PIN_STATE_CHANGE_SUCCESS,    // 修改成功
} PinState_t;

/**
 * @brief 初始化PIN解锁模块
 */
void PinUnlock_Init(void);

/**
 * @brief 启动PIN解锁界面
 * @param mode 模式：PIN_MODE_UNLOCK 或 PIN_MODE_CHANGE
 */
void PinUnlock_Start(PinMode_t mode);

/**
 * @brief 处理数字键输入 (0-9)
 * @param num 输入的数字
 */
void PinUnlock_InputNumber(uint8_t num);

/**
 * @brief 处理删除键（删除最后一位）
 */
void PinUnlock_Delete(void);

/**
 * @brief 处理确认键
 */
void PinUnlock_Confirm(void);

/**
 * @brief 处理取消键（返回上级或清空）
 */
void PinUnlock_Cancel(void);

/**
 * @brief PIN解锁任务（绘制界面）
 * @param u8 u8g2显示对象
 */
void PinUnlock_Draw(u8g2_t* u8);

/**
 * @brief 获取当前状态
 * @return 当前PIN解锁状态
 */
PinState_t PinUnlock_GetState(void);

/**
 * @brief 检查是否处于活动状态
 * @return 1: 活动中, 0: 空闲
 */
uint8_t PinUnlock_IsActive(void);

/**
 * @brief 检查上次是否成功
 * @return 1: 上次操作成功, 0: 失败或其他状态
 */
uint8_t PinUnlock_WasSuccess(void);

/**
 * @brief 设置静默模式（不显示成功提示）
 * @param silent 1: 静默模式, 0: 正常模式
 */
void PinUnlock_SetSilentMode(uint8_t silent);

/**
 * @brief 检查是否处于锁定状态
 * @return 1: 已锁定, 0: 未锁定
 */
uint8_t PinUnlock_IsLocked(void);

/**
 * @brief 重置PIN为默认密码（用于恢复出厂设置）
 */
void PinUnlock_ResetToDefault(void);

#endif /* __PIN_UNLOCK_H__ */
