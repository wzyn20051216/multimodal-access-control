#ifndef __FINGERPRINT_APP_H__
#define __FINGERPRINT_APP_H__

#include <stdint.h>
#include "u8g2.h"
#include "mydefine.h"
/* 指纹应用模式 */
typedef enum {
    FP_MODE_VERIFY,    /* 验证模式（解锁） */
    FP_MODE_ENROLL,    /* 录入模式 */
    FP_MODE_VIEW,      /* 查看模式 */
    FP_MODE_DELETE,    /* 删除模式 */
} FingerprintMode_t;

/* 指纹应用状态 */
typedef enum {
    FP_STATE_IDLE,              /* 空闲 */
    
    /* 验证模式状态 */
    FP_STATE_VERIFY_WAIT,       /* 等待按压指纹 */
    FP_STATE_VERIFY_SUCCESS,    /* 验证成功 */
    FP_STATE_VERIFY_FAILED,     /* 验证失败 */
    FP_STATE_LOCKED,            /* 锁定状态（失败5次） */
    
    /* 录入模式状态 */
    FP_STATE_ENROLL_WAIT1,      /* 等待第1次按压 */
    FP_STATE_ENROLL_PROCESS1,   /* 处理第1次按压 */
    FP_STATE_ENROLL_LIFT,       /* 等待抬起手指 */
    FP_STATE_ENROLL_WAIT2,      /* 等待第2次按压 */
    FP_STATE_ENROLL_PROCESS2,   /* 处理第2次按压 */
    FP_STATE_ENROLL_MERGE,      /* 合并模板 */
    FP_STATE_ENROLL_SUCCESS,    /* 录入成功 */
    FP_STATE_ENROLL_FAILED,     /* 录入失败 */
    FP_STATE_ENROLL_TIMEOUT,    /* 录入超时 */
    
    /* 特殊提示状态 */
    FP_STATE_NO_FINGERPRINT,    /* 无指纹提示 */
    
    /* 查看模式状态 */
    FP_STATE_VIEW_LIST,         /* 查看指纹列表 */
    
    /* 删除模式状态 */
    FP_STATE_DELETE_SELECT,     /* 选择要删除的指纹ID */
    FP_STATE_DELETE_CONFIRM,    /* 确认删除 */
    FP_STATE_DELETE_SUCCESS,    /* 删除成功 */
    FP_STATE_DELETE_FAILED,     /* 删除失败 */
} FingerprintState_t;

/**
 * @brief 初始化指纹应用模块
 */
void FingerprintApp_Init(void);

/**
 * @brief 启动指纹应用
 * @param mode 模式：FP_MODE_VERIFY（验证）、FP_MODE_ENROLL（录入）、FP_MODE_VIEW（查看）
 * @note 录入和查看模式需要先通过PIN验证
 */
void FingerprintApp_Start(FingerprintMode_t mode);

/**
 * @brief 请求需要PIN验证的指纹操作
 * @param mode 模式：FP_MODE_ENROLL（录入）、FP_MODE_VIEW（查看）、FP_MODE_DELETE（删除）
 * @note 会先启动PIN验证，验证成功后再启动指纹应用
 */
void FingerprintApp_RequestWithPIN(FingerprintMode_t mode);

/**
 * @brief 检查PIN验证结果并启动指纹应用
 * @note 需要在Oled_Task中调用，检测PIN验证完成
 */
void FingerprintApp_CheckPINResult(void);

/**
 * @brief 取消指纹操作
 */
void FingerprintApp_Cancel(void);

/**
 * @brief 设置删除指纹的ID（用于删除界面按键控制）
 * @param id 要删除的ID（内部ID 0-9，显示时+1为1-10）
 * @param all_flag 是否删除所有（1:删除全部，0:删除单个）
 */
void FingerprintApp_SetDeleteState(uint16_t id, uint8_t all_flag);

/**
 * @brief 确认删除指纹（执行删除操作）
 */
void FingerprintApp_ConfirmDelete(void);

/**
 * @brief 获取删除相关状态（用于UI显示）
 * @param id 输出：当前选择的ID
 * @param all_flag 输出：是否删除全部
 */
void FingerprintApp_GetDeleteState(uint16_t* id, uint8_t* all_flag);

/**
 * @brief 绘制指纹应用界面
 * @param u8 u8g2显示对象指针
 */
void FingerprintApp_Draw(u8g2_t* u8);

/**
 * @brief 指纹应用后台任务（处理状态机）
 * @note 需要在主循环中定期调用
 */
void FingerprintApp_Task(void);

/**
 * @brief 获取当前状态
 * @return 当前指纹应用状态
 */
FingerprintState_t FingerprintApp_GetState(void);

/**
 * @brief 检查是否处于活动状态
 * @return 1: 活动中, 0: 空闲
 */
uint8_t FingerprintApp_IsActive(void);

/**
 * @brief 检查上次操作是否成功
 * @return 1: 上次操作成功, 0: 失败或其他状态
 */
uint8_t FingerprintApp_WasSuccess(void);

/**
 * @brief 检查是否处于锁定状态
 * @return 1: 已锁定, 0: 未锁定
 */
uint8_t FingerprintApp_IsLocked(void);

#endif /* __FINGERPRINT_APP_H__ */

