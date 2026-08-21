#ifndef __FACTORY_RESET_H
#define __FACTORY_RESET_H

#include <stdint.h>
#include "u8g2.h"

/* 恢复出厂设置状态 */
typedef enum {
    RESET_STATE_CONFIRM,      // 确认界面（是/否）
    RESET_STATE_PIN_VERIFY,   // PIN密码验证
    RESET_STATE_PROCESSING,   // 正在恢复
    RESET_STATE_SUCCESS,      // 恢复成功
    RESET_STATE_FAILED,       // 恢复失败
    RESET_STATE_CANCELLED,    // 取消操作
    RESET_STATE_IDLE          // 空闲状态
} FactoryResetState;

/* 初始化恢复出厂设置模块 */
void FactoryReset_Init(void);

/* 启动恢复出厂设置流程 */
void FactoryReset_Start(void);

/* 取消恢复出厂设置 */
void FactoryReset_Cancel(void);

/* 获取当前状态 */
FactoryResetState FactoryReset_GetState(void);

/* 处理按键事件 */
uint8_t FactoryReset_HandleKey(uint16_t key_id);

/* 绘制UI */
void FactoryReset_Draw(u8g2_t* u8);

/* 任务循环（处理状态机） */
void FactoryReset_Task(void);

#endif /* __FACTORY_RESET_H */

