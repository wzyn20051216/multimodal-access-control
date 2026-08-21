#ifndef __NFC_APP_H__
#define __NFC_APP_H__

#include <stdint.h>
#include "xh3650.h"
#include "u8g2.h"

/* ========== NFC应用状态机 ========== */
typedef enum {
    NFC_STATE_IDLE = 0,         // 空闲（未激活）
    NFC_STATE_WAIT_CARD,        // 等待刷卡
    NFC_STATE_READING,          // 读卡中
    NFC_STATE_VERIFY_SUCCESS,   // 验证成功
    NFC_STATE_VERIFY_FAIL,      // 验证失败
    NFC_STATE_ADD_CARD,         // 录入新卡
    NFC_STATE_ADD_SUCCESS,      // 录入成功
    NFC_STATE_ADD_FAIL,         // 录入失败
    NFC_STATE_DELETE_CARD,      // 删除卡片
    NFC_STATE_VIEW_LIST,        // 查看卡片列表
} NfcState_t;

/* ========== 配置参数 ========== */
#define MAX_NFC_CARDS           10     // 最大授权卡片数量
#define NFC_SUCCESS_DISPLAY_TIME 1000  // 成功提示显示时间（ms）
#define NFC_FAIL_DISPLAY_TIME   2000   // 失败提示显示时间（ms）

/* ========== 初始化和任务 ========== */

/**
 * @brief 初始化NFC应用
 */
void NfcApp_Init(void);

/**
 * @brief NFC应用任务（需要在scheduler中周期调用）
 */
void NfcApp_Task(void);

/* ========== 状态控制 ========== */

/**
 * @brief 开始NFC验证模式（门禁解锁）
 */
void NfcApp_StartVerify(void);

/**
 * @brief 开始NFC录入模式（添加新卡）
 */
void NfcApp_StartEnroll(void);

/**
 * @brief 开始NFC删除模式
 */
void NfcApp_StartDelete(void);

/**
 * @brief 查看已授权卡片列表
 */
void NfcApp_StartViewList(void);

/**
 * @brief 取消当前操作，返回主界面
 */
void NfcApp_Cancel(void);

/**
 * @brief 检查NFC应用是否处于激活状态
 * @return 1:激活, 0:未激活
 */
uint8_t NfcApp_IsActive(void);

/**
 * @brief 获取当前NFC应用状态
 * @return 当前状态
 */
NfcState_t NfcApp_GetState(void);

/**
 * @brief 获取已授权卡片数量
 * @return 卡片数量
 */
uint8_t NfcApp_GetCardCount(void);

/* ========== 绘图接口（OLED显示）========== */

/**
 * @brief 绘制NFC应用界面
 * @param u8 u8g2对象指针
 */
void NfcApp_Draw(u8g2_t* u8);

#endif /* __NFC_APP_H__ */

