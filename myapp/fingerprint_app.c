#include "fingerprint_app.h"
#include "as608.h"
#include "pin_unlock.h"
#include "stm32f4xx_hal.h"
#include "usart.h"
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "FreeRTOS.h"
#include "task.h"
#include "fusion_engine.h"  /* 融合决策引擎 */

/* 外部声明串口调试函数 */


/* 常量定义 */
#define MAX_VERIFY_FAILURES  5       /* 最大验证失败次数 */
#define LOCKOUT_DURATION     60000UL /* 锁定时长（60秒） */
#define FAILURE_RESET_TIMEOUT 60000UL /* 失败计数重置超时（60秒，无操作则清零）*/
#define SUCCESS_DISPLAY_DURATION  1000UL  /* 成功界面显示时长（1秒） */
#define FAILURE_DISPLAY_DURATION  2000UL  /* 失败界面显示时长（2秒） */
#define ENROLL_TIMEOUT       5000UL  /* 录入等待超时时长（5秒） */
#define MAX_FINGERPRINT_NUM  10      /* 最大指纹数量（限制为10个） */

/* 运行时变量 */
static FingerprintState_t s_state = FP_STATE_IDLE;

/* 验证失败计数和锁定相关 */
static uint8_t s_verify_fail_count = 0;   /* 验证失败次数 */
static uint32_t s_lock_start_time = 0;    /* 锁定开始时间 */
static uint32_t s_last_verify_attempt_time = 0; /* 上次尝试验证的时间 */
static uint32_t s_success_time = 0;       /* 成功状态开始时间 */
static uint32_t s_failure_time = 0;       /* 失败状态开始时间 */
static uint8_t s_was_success = 0;         /* 标记上次操作是否成功 */

/* 录入相关 */
static uint16_t s_enroll_id = 1;          /* 要录入的指纹ID */
static uint32_t s_enroll_start_time = 0;  /* 录入步骤开始时间（用于超时检测） */
static char s_message[64];                /* 消息缓冲区 */
static char s_draw_buffer[32];            /* UI绘制缓冲区（避免栈溢出） */
static uint16_t s_fingerprint_count = 0;  /* 缓存的指纹数量（避免每次都查询） */


/* 删除相关 */
static uint16_t s_delete_id = 0;          /* 要删除的指纹ID（0-9） */
static uint8_t s_delete_all_flag = 0;     /* 是否删除所有指纹 */

/* PIN验证相关 */
static FingerprintMode_t s_pending_mode = FP_MODE_VERIFY;  /* 等待PIN验证的操作模式 */
static uint8_t s_waiting_pin = 0;        /* 是否正在等待PIN验证 */

/**
 * @brief 初始化指纹应用模块
 */
void FingerprintApp_Init(void)
{
    s_state = FP_STATE_IDLE;
    s_verify_fail_count = 0;
    s_lock_start_time = 0;
    s_success_time = 0;
    s_failure_time = 0;
    s_was_success = 0;
    s_waiting_pin = 0;
    s_fingerprint_count = 0;
    s_enroll_id = 0;
    
    /* 获取AS608中已有的指纹数量，从下一个ID开始录入 */
    /* 注意：这里可能阻塞，但只在初始化时执行一次 */
    /* AS608的PageID从0开始，所以第一个指纹ID=0，第二个ID=1，以此类推 */
    if (AS60x_GetValidTmplNum(&s_fingerprint_count) == AS60X_OK) {
        s_enroll_id = s_fingerprint_count;  /* 从已有数量的ID开始（即下一个可用ID） */
        if (s_enroll_id >= MAX_FINGERPRINT_NUM) {
            /* 超过最大数量限制，设置为10表示已满 */
            s_enroll_id = MAX_FINGERPRINT_NUM;
        }
    } else {
        /* 获取失败（可能是模块未连接），默认从0开始 */
        s_fingerprint_count = 0;
        s_enroll_id = 0;
    }
}

/**
 * @brief 请求需要PIN验证的指纹操作
 * @param mode 模式：FP_MODE_ENROLL（录入）、FP_MODE_VIEW（查看）
 */
void FingerprintApp_RequestWithPIN(FingerprintMode_t mode)
{
    s_pending_mode = mode;
    s_waiting_pin = 1;
    /* 启动PIN验证（静默模式，不显示成功提示） */
    PinUnlock_SetSilentMode(1);
    PinUnlock_Start(PIN_MODE_UNLOCK);
}

/**
 * @brief 检查PIN验证结果并启动指纹应用
 * @note 需要在主循环中调用，检测PIN验证完成
 */
void FingerprintApp_CheckPINResult(void)
{
    /* 如果正在等待PIN验证，且PIN界面已关闭 */
    if (s_waiting_pin && !PinUnlock_IsActive())
    {
        s_waiting_pin = 0;
        
        /* 如果PIN验证成功，启动指纹应用 */
        if (PinUnlock_WasSuccess())
        {
            FingerprintApp_Start(s_pending_mode);
        }
        /* 否则不做任何操作（返回菜单） */
    }
}

/**
 * @brief 启动指纹应用
 */
void FingerprintApp_Start(FingerprintMode_t mode)
{
    /* 变量声明（C89标准要求在函数开头） */
    uint32_t elapsed;
    
    /* 初始化变量 */
    elapsed = 0;
    
    s_was_success = 0;  /* 清除成功标记 */
    
    /* 检查是否处于全局锁定状态（仅验证模式） */
    if (mode == FP_MODE_VERIFY && s_verify_fail_count >= MAX_VERIFY_FAILURES) {
        elapsed = HAL_GetTick() - s_lock_start_time;
        if (elapsed < LOCKOUT_DURATION) {
            /* 仍在锁定期内 */
            s_state = FP_STATE_LOCKED;
            return;
        } else {
            /* 锁定期已过，解除锁定 */
            s_verify_fail_count = 0;
        }
    }
    
    /* 根据模式进入对应状态 */
    switch (mode) {
        case FP_MODE_VERIFY:
            /* 验证模式：使用缓存的指纹数量（避免阻塞） */
            if (s_fingerprint_count == 0) {
                /* 没有录入任何指纹，显示提示 */
                s_state = FP_STATE_NO_FINGERPRINT;
                s_failure_time = HAL_GetTick();
            } else {
                /* 有指纹，进入验证等待 */
                s_state = FP_STATE_VERIFY_WAIT;
            }
            break;
        case FP_MODE_ENROLL:
            s_state = FP_STATE_ENROLL_WAIT1;
            s_enroll_start_time = HAL_GetTick();  /* 记录开始时间 */
            break;
        case FP_MODE_VIEW:
            s_state = FP_STATE_VIEW_LIST;
            break;
        case FP_MODE_DELETE:
            /* 删除模式：检查是否有指纹 */
            if (s_fingerprint_count == 0) {
                /* 没有指纹可删除 */
                s_state = FP_STATE_NO_FINGERPRINT;
                s_failure_time = HAL_GetTick();
            } else {
                /* 有指纹，进入删除选择界面 */
                s_delete_id = 0;
                s_delete_all_flag = 0;
                s_state = FP_STATE_DELETE_SELECT;
            }
            break;
    }
}

/**
 * @brief 取消指纹操作
 */
void FingerprintApp_Cancel(void)
{
    extern uint8_t g_ui_in_menu;
    
    /* 如果正在验证，设置中断标志 */
    if (s_state == FP_STATE_VERIFY_WAIT) {
        AS60x_CancelVerify();  /* 中断正在进行的验证循环 */
    }
    
    s_state = FP_STATE_IDLE;
    g_ui_in_menu = 0;  /* 退出菜单，返回主界面 */
}

/**
 * @brief 设置删除指纹的ID（用于删除界面按键控制）
 */
void FingerprintApp_SetDeleteState(uint16_t id, uint8_t all_flag)
{
    s_delete_id = id;
    s_delete_all_flag = all_flag;
}

/**
 * @brief 确认删除指纹（执行删除操作）
 */
void FingerprintApp_ConfirmDelete(void)
{
    s_state = FP_STATE_DELETE_CONFIRM;
}

/**
 * @brief 获取删除相关状态（用于UI显示）
 */
void FingerprintApp_GetDeleteState(uint16_t* id, uint8_t* all_flag)
{
    if (id) *id = s_delete_id;
    if (all_flag) *all_flag = s_delete_all_flag;
}

/**
 * @brief 指纹应用后台任务（处理状态机和AS608通信）
 */
void FingerprintApp_Task(void)
{
    /* 变量声明（C89标准要求在函数开头） */
    AS60x_Status status;
    uint16_t page_id;
    uint16_t score;
    
    /* 初始化变量 */
    status = AS60X_OK;
    page_id = 0;
    score = 0;
    
    switch (s_state) {
        case FP_STATE_IDLE:
            /* 空闲状态，不做任何处理 */
            break;
            
        /* ========== 验证模式 ========== */
        case FP_STATE_VERIFY_WAIT:
            /* 检查距离上次尝试的时间，如果超过超时时间，重置失败计数 */
            if (s_last_verify_attempt_time > 0 && 
                (HAL_GetTick() - s_last_verify_attempt_time) > FAILURE_RESET_TIMEOUT) {
                s_verify_fail_count = 0;  /* 超时重置失败计数 */
            }
            
            /* 记录本次尝试时间 */
            s_last_verify_attempt_time = HAL_GetTick();
            
            /* 等待并验证指纹 */
            status = AS60x_VerifyFingerprint(&page_id, &score);
            
            if (status == AS60X_OK) {
                /* 验证成功 */
                snprintf(s_message, sizeof(s_message), "ID:%u Score:%u", page_id + 1, score);  /* 显示时+1，用户看到1-10 */
                s_state = FP_STATE_VERIFY_SUCCESS;
                s_success_time = HAL_GetTick();
                s_verify_fail_count = 0;  /* 重置失败计数 */
                s_last_verify_attempt_time = 0;  /* 清除上次尝试时间 */
                s_was_success = 1;
                
                /* 提交指纹认证成功到融合引擎 */
                float confidence = (float)score / 255.0f;  /* AS608分数归一化到[0,1] */
                FusionEngine_SubmitFingerprint(AUTH_RESULT_SUCCESS, confidence, page_id);
                
            } else if (status != AS60X_NO_FINGER) {
                /* 验证失败（排除未检测到手指的情况） */
                s_verify_fail_count++;
                
                /* 提交指纹认证失败到融合引擎 */
                FusionEngine_SubmitFingerprint(AUTH_RESULT_FAILED, 0.9f, 0xFFFF);
                
                if (s_verify_fail_count >= MAX_VERIFY_FAILURES) {
                    /* 失败5次，进入锁定 */
                    s_state = FP_STATE_LOCKED;
                    s_lock_start_time = HAL_GetTick();
                } else {
                    /* 显示失败信息 */
                    s_state = FP_STATE_VERIFY_FAILED;
                    s_failure_time = HAL_GetTick();
                }
            }
            /* 如果是NO_FINGER，继续等待 */
            break;
            
        case FP_STATE_VERIFY_SUCCESS:
            /* 成功界面，1秒后自动退出到主界面 */
            if (HAL_GetTick() - s_success_time >= SUCCESS_DISPLAY_DURATION) {
                extern uint8_t g_ui_in_menu;
                s_state = FP_STATE_IDLE;
                g_ui_in_menu = 0;  /* 退出到主界面，用户可继续其他认证（60秒融合窗口）*/
            }
            break;
            
        case FP_STATE_VERIFY_FAILED:
            /* 失败界面，2秒后返回等待 */
            if (HAL_GetTick() - s_failure_time >= FAILURE_DISPLAY_DURATION) {
                s_state = FP_STATE_VERIFY_WAIT;
            }
            break;
            
        case FP_STATE_LOCKED:
            /* 锁定状态，检查是否解锁 */
            if (HAL_GetTick() - s_lock_start_time >= LOCKOUT_DURATION) {
                s_state = FP_STATE_IDLE;
                s_verify_fail_count = 0;
            }
            break;
            
        /* ========== 录入模式（非阻塞式状态机） ========== */
        case FP_STATE_ENROLL_WAIT1:
            /* 检查指纹库是否已满 */
            if (s_enroll_id > MAX_FINGERPRINT_NUM) {
                /* 指纹库已满，显示错误 */
                snprintf(s_message, sizeof(s_message), "Full (%u/%u)", MAX_FINGERPRINT_NUM, MAX_FINGERPRINT_NUM);
                s_state = FP_STATE_ENROLL_FAILED;
                s_failure_time = HAL_GetTick();
                break;
            }
            
            /* 等待第1次按压指纹（5秒超时） */
            if (HAL_GetTick() - s_enroll_start_time >= ENROLL_TIMEOUT) {
                /* 超时 */
                s_state = FP_STATE_ENROLL_TIMEOUT;
                s_failure_time = HAL_GetTick();
                break;
            }
            
            status = AS60x_GetImage();
            if (status == AS60X_OK) {
                /* 检测到手指，进入处理阶段 */
                s_state = FP_STATE_ENROLL_PROCESS1;
            }
            break;
            
        case FP_STATE_ENROLL_PROCESS1:
            /* 处理第1次按压：生成特征到CharBuffer1 */
            status = AS60x_GenChar(1);  /* CharBuffer1 */
            if (status == AS60X_OK) {
                /* 成功，进入等待抬起阶段 */
                s_state = FP_STATE_ENROLL_LIFT;
                s_enroll_start_time = HAL_GetTick();  /* 重置计时器 */
            } else {
                /* 失败（图像质量差等） */
                snprintf(s_message, sizeof(s_message), "Step1 Err:%d", status);
                s_state = FP_STATE_ENROLL_FAILED;
                s_failure_time = HAL_GetTick();
            }
            break;
            
        case FP_STATE_ENROLL_LIFT:
            /* 等待抬起手指 */
            status = AS60x_GetImage();
            if (status == AS60X_NO_FINGER) {
                /* 手指已抬起，进入等待第2次按压 */
                s_state = FP_STATE_ENROLL_WAIT2;
                s_enroll_start_time = HAL_GetTick();  /* 重置计时器 */
            }
            /* 如果手指一直按着，就一直等待（可选：也可以加超时） */
            break;
            
        case FP_STATE_ENROLL_WAIT2:
            /* 等待第2次按压指纹（5秒超时） */
            if (HAL_GetTick() - s_enroll_start_time >= ENROLL_TIMEOUT) {
                /* 超时 */
                s_state = FP_STATE_ENROLL_TIMEOUT;
                s_failure_time = HAL_GetTick();
                break;
            }
            
            status = AS60x_GetImage();
            if (status == AS60X_OK) {
                /* 检测到手指，进入处理阶段 */
                s_state = FP_STATE_ENROLL_PROCESS2;
            }
            break;
            
        case FP_STATE_ENROLL_PROCESS2:
            /* 处理第2次按压：生成特征到CharBuffer2 */
            status = AS60x_GenChar(2);  /* CharBuffer2 */
            if (status == AS60X_OK) {
                /* 成功，进入合并阶段 */
                s_state = FP_STATE_ENROLL_MERGE;
            } else {
                /* 失败（图像质量差等） */
                snprintf(s_message, sizeof(s_message), "Step2 Err:%d", status);
                s_state = FP_STATE_ENROLL_FAILED;
                s_failure_time = HAL_GetTick();
            }
            break;
            
        case FP_STATE_ENROLL_MERGE:
            /* 合并两次特征并存储 */
            /* FreeRTOS: 临时挂起调度器，防止 UART 通信被打断 */
            vTaskSuspendAll();
            
            status = AS60x_RegModel();
            if (status != AS60X_OK) {
                xTaskResumeAll();  /* 恢复调度器 */
                /* 合并失败（两次指纹不一致） */
                snprintf(s_message, sizeof(s_message), "Mismatch");
                s_state = FP_STATE_ENROLL_FAILED;
                s_failure_time = HAL_GetTick();
                break;
            }
            
            /* 存储到Flash（仍在挂起状态） */
            status = AS60x_StoreChar(2, s_enroll_id);  /* 从CharBuffer2存储 */
            
            /* 恢复调度器（无论成功失败都要恢复） */
            xTaskResumeAll();
            
            if (status == AS60X_OK) {
                /* 录入成功 */
                snprintf(s_message, sizeof(s_message), "ID:%u", s_enroll_id + 1);  /* 显示时+1，用户看到1-10 */
                s_state = FP_STATE_ENROLL_SUCCESS;
                s_success_time = HAL_GetTick();
                s_was_success = 1;
                s_enroll_id++;  /* 自动递增ID */
                s_fingerprint_count++;  /* 更新指纹数量缓存 */
            } else {
                /* 存储失败 */
                snprintf(s_message, sizeof(s_message), "Store Err:%d", status);
                s_state = FP_STATE_ENROLL_FAILED;
                s_failure_time = HAL_GetTick();
            }
            break;
            
        case FP_STATE_ENROLL_SUCCESS:
            /* 成功界面，1秒后自动退出 */
            if (HAL_GetTick() - s_success_time >= SUCCESS_DISPLAY_DURATION) {
                s_state = FP_STATE_IDLE;
            }
            break;
            
        case FP_STATE_ENROLL_FAILED:
        case FP_STATE_ENROLL_TIMEOUT:
        case FP_STATE_NO_FINGERPRINT:
            /* 失败/超时/无指纹提示界面，2秒后自动退出 */
            if (HAL_GetTick() - s_failure_time >= FAILURE_DISPLAY_DURATION) {
                s_state = FP_STATE_IDLE;
            }
            break;
            
        /* ========== 查看模式 ========== */
        case FP_STATE_VIEW_LIST:
            /* TODO: 实现查看指纹列表功能 */
            break;
            
        /* ========== 删除模式 ========== */
        case FP_STATE_DELETE_SELECT:
            /* 选择ID界面，由按键控制（在key_app中处理） */
            break;
            
        case FP_STATE_DELETE_CONFIRM:
            /* 执行删除操作 */
            if (s_delete_all_flag) {
                /* 删除所有指纹 */
                status = AS60x_EmptyDatabase();
                if (status == AS60X_OK) {
                    snprintf(s_message, sizeof(s_message), "All Deleted");
                    s_state = FP_STATE_DELETE_SUCCESS;
                    s_success_time = HAL_GetTick();
                    s_was_success = 1;
                    s_fingerprint_count = 0;  /* 清空计数 */
                    s_enroll_id = 0;  /* 重置录入ID */
                } else {
                    snprintf(s_message, sizeof(s_message), "Del All Fail:%d", status);
                    s_state = FP_STATE_DELETE_FAILED;
                    s_failure_time = HAL_GetTick();
                }
            } else {
                /* 删除单个指纹（PageID从0开始，s_delete_id=0代表第1个指纹） */
                my_printf(&huart1, "[FP] 准备删除指纹 ID=%u (显示ID=%u)\r\n", s_delete_id, s_delete_id + 1);
                status = AS60x_DeleteChar(s_delete_id, 1);
                if (status == AS60X_OK) {
                    snprintf(s_message, sizeof(s_message), "Deleted ID:%u", s_delete_id + 1);  /* 显示时+1 */
                    s_state = FP_STATE_DELETE_SUCCESS;
                    s_success_time = HAL_GetTick();
                    s_was_success = 1;
                    if (s_fingerprint_count > 0) {
                        s_fingerprint_count--;  /* 减少计数 */
                    }
                    /* 重新查询指纹数量 */
                    AS60x_GetValidTmplNum(&s_fingerprint_count);
                } else {
                    /* 显示详细错误信息 */
                    snprintf(s_message, sizeof(s_message), "ID %u Not Found", s_delete_id + 1);  /* 显示时+1 */
                    s_state = FP_STATE_DELETE_FAILED;
                    s_failure_time = HAL_GetTick();
                }
            }
            break;
            
        case FP_STATE_DELETE_SUCCESS:
            /* 成功界面，1秒后自动退出 */
            if (HAL_GetTick() - s_success_time >= SUCCESS_DISPLAY_DURATION) {
                s_state = FP_STATE_IDLE;
            }
            break;
            
        case FP_STATE_DELETE_FAILED:
            /* 失败界面，2秒后自动退出 */
            if (HAL_GetTick() - s_failure_time >= FAILURE_DISPLAY_DURATION) {
                s_state = FP_STATE_IDLE;
            }
            break;
    }
}

/**
 * @brief 绘制指纹应用界面（美化版）
 * @note 使用静态缓冲区避免堆栈溢出
 */
void FingerprintApp_Draw(u8g2_t* u8)
{
    /* 变量声明（C89标准要求在函数开头） */
    uint32_t elapsed = 0;
    uint32_t remain_sec = 0;
    u8g2_uint_t tw = 0;
    u8g2_uint_t cx = 0;
    uint8_t i = 0;  /* 循环变量 */
    
    /* 检查参数 */
    if (!u8) return;
    
    u8g2_ClearBuffer(u8);
    u8g2_SetDrawColor(u8, 1);
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
    
    switch (s_state) {
        case FP_STATE_IDLE:
            break;
            
        /* ========== 验证模式界面 ========== */
        case FP_STATE_VERIFY_WAIT:
            /* 绘制指纹图标（简化版） */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 8, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 4, U8G2_DRAW_ALL);
            /* 绘制指纹纹路（简化） */
            for (i = 0; i < 3; i++) {
                u8g2_DrawHLine(u8, 52 + i*2, 18 + i*2, 8);
                u8g2_DrawHLine(u8, 68 - i*2, 18 + i*2, 8);
            }
            
            /* 提示文字 */
            tw = u8g2_GetUTF8Width(u8, "\xE8\xAF\xB7\xE6\x8C\x89\xE5\x8E\x8B\xE6\x8C\x87\xE7\xBA\xB9");  /* "请按压指纹" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 45, "\xE8\xAF\xB7\xE6\x8C\x89\xE5\x8E\x8B\xE6\x8C\x87\xE7\xBA\xB9");
            
            /* 重要提示：保持按压 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            tw = u8g2_GetUTF8Width(u8, "\xE4\xBF\x9D\xE6\x8C\x81 2-3 \xE7\xA7\x92");  /* "保持 2-3 秒" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 54, "\xE4\xBF\x9D\xE6\x8C\x81 2-3 \xE7\xA7\x92");
            
            /* 底部提示 */
            u8g2_DrawStr(u8, 30, 63, "*:Cancel");
            break;
            
        case FP_STATE_VERIFY_SUCCESS:
            /* 绘制成功图标（勾） */
            u8g2_DrawCircle(u8, 64, 20, 14, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 13, U8G2_DRAW_ALL);
            u8g2_DrawLine(u8, 57, 20, 61, 25);
            u8g2_DrawLine(u8, 61, 25, 71, 15);
            u8g2_DrawLine(u8, 57, 21, 61, 26);
            u8g2_DrawLine(u8, 61, 26, 71, 16);
            
            /* 成功文字 - 根据融合决策动态显示 */
            {
                FusionDecision_t decision = FusionEngine_GetDecision();
                float fusion_score = FusionEngine_GetScore();
                const char* msg;
                
                if (decision == DECISION_GRANT) {
                    msg = "\xE6\x8E\x88\xE6\x9D\x83\xE9\x80\x9A\xE8\xBF\x87!";  /* "授权通过!" */
                } else if (decision == DECISION_DENY && fusion_score >= 0.90f) {
                    msg = "\xE8\xAF\xB7\xE8\xBE\x93\xE5\x85\xA5PIN";  /* "请输入PIN" */
                } else if (decision == DECISION_DENY) {
                    msg = "\xE8\xAE\xA4\xE8\xAF\x81\xE5\xA4\xB1\xE8\xB4\xA5!";  /* "认证失败!" */
                } else {
                    msg = "\xE7\xBB\xA7\xE7\xBB\xAD\xE8\xAE\xA4\xE8\xAF\x81";  /* "继续认证" */
                }
                
                tw = u8g2_GetUTF8Width(u8, msg);
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 45, msg);
            }
            
            /* 显示ID和分数 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            tw = u8g2_GetStrWidth(u8, s_message);
            cx = (128 - tw) / 2;
            u8g2_DrawStr(u8, cx, 54, s_message);
            
            /* 显示融合分数和决策状态 */
            {
                float fusion_score = FusionEngine_GetScore();
                FusionDecision_t decision = FusionEngine_GetDecision();
                /* 只显示正向分数[0.0, 1.0]，负数显示为0 */
                int score_percent = (fusion_score > 0.0f) ? (int)(fusion_score * 100.0f) : 0;
                
                char fusion_str[16];
                const char* decision_icon = (decision == DECISION_GRANT) ? "OK" : 
                                           (decision == DECISION_DENY) ? "NO" : "->";
                snprintf(fusion_str, sizeof(fusion_str), "%s %d%%", decision_icon, score_percent);
                tw = u8g2_GetStrWidth(u8, fusion_str);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 62, fusion_str);
            }
            break;
            
        case FP_STATE_VERIFY_FAILED:
            elapsed = HAL_GetTick() - s_failure_time;
            if (elapsed < FAILURE_DISPLAY_DURATION) {
                /* 绘制错误图标（叉） */
                u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
                u8g2_DrawLine(u8, 57, 13, 71, 27);
                u8g2_DrawLine(u8, 71, 13, 57, 27);
                u8g2_DrawLine(u8, 58, 13, 72, 27);
                u8g2_DrawLine(u8, 72, 13, 58, 27);
                
                /* 错误文字 */
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "\xE9\xAA\x8C\xE8\xAF\x81\xE5\xA4\xB1\xE8\xB4\xA5! (%u/%u)", s_verify_fail_count, MAX_VERIFY_FAILURES);  /* "验证失败! (X/5)" */
                tw = u8g2_GetUTF8Width(u8, s_draw_buffer);
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 44, s_draw_buffer);
                
                /* 倒计时提示 */
                remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Retry in %lus", remain_sec);
                u8g2_DrawStr(u8, 30, 63, s_draw_buffer);
            }
            break;
            
        case FP_STATE_LOCKED:
            elapsed = HAL_GetTick() - s_lock_start_time;
            if (elapsed < LOCKOUT_DURATION) {
                /* 绘制锁定图标 */
                u8g2_DrawRFrame(u8, 56, 22, 16, 12, 2);
                u8g2_DrawFrame(u8, 60, 15, 8, 8);
                u8g2_DrawDisc(u8, 64, 27, 2, U8G2_DRAW_ALL);
                
                /* "已锁定"文字 */
                remain_sec = (LOCKOUT_DURATION - elapsed) / 1000;
                tw = u8g2_GetUTF8Width(u8, "\xE5\xB7\xB2\xE9\x94\x81\xE5\xAE\x9A");  /* "已锁定" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 46, "\xE5\xB7\xB2\xE9\x94\x81\xE5\xAE\x9A");
                
                /* 倒计时 */
                u8g2_SetFont(u8, u8g2_font_10x20_tf);
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "%02lu:%02lu", remain_sec / 60, remain_sec % 60);
                tw = u8g2_GetStrWidth(u8, s_draw_buffer);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 62, s_draw_buffer);
            }
            break;
            
        /* ========== 录入模式界面 ========== */
        case FP_STATE_ENROLL_WAIT1:
            /* 等待第1次按压（带倒计时） */
            elapsed = HAL_GetTick() - s_enroll_start_time;
            remain_sec = (ENROLL_TIMEOUT - elapsed) / 1000 + 1;
            
            /* 指纹图标 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 8, U8G2_DRAW_ALL);
            
            /* 标题（显示当前ID和总数，用户看到1-10） */
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "\xE5\xBD\x95\xE5\x85\xA5\xE6\x8C\x87\xE7\xBA\xB9 %u/%u", s_enroll_id + 1, MAX_FINGERPRINT_NUM);  /* "录入指纹 X/10" */
            tw = u8g2_GetUTF8Width(u8, s_draw_buffer);
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 40, s_draw_buffer);
            
            /* 步骤提示 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 15, 52, "Step 1/2: Press now");
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Timeout: %lus", remain_sec);
            u8g2_DrawStr(u8, 35, 60, s_draw_buffer);
            break;
            
        case FP_STATE_ENROLL_PROCESS1:
            /* 处理第1次按压 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawDisc(u8, 64, 20, 8, U8G2_DRAW_ALL);
            
            tw = u8g2_GetUTF8Width(u8, "\xE5\xA4\x84\xE7\x90\x86\xE4\xB8\xAD...");  /* "处理中..." */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 44, "\xE5\xA4\x84\xE7\x90\x86\xE4\xB8\xAD...");
            break;
            
        case FP_STATE_ENROLL_LIFT:
            /* 等待抬起手指 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 8, U8G2_DRAW_ALL);
            
            tw = u8g2_GetUTF8Width(u8, "\xE8\xAF\xB7\xE6\x8A\xAC\xE8\xB5\xB7\xE6\x89\x8B\xE6\x8C\x87");  /* "请抬起手指" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 44, "\xE8\xAF\xB7\xE6\x8A\xAC\xE8\xB5\xB7\xE6\x89\x8B\xE6\x8C\x87");
            
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 35, 58, "Step 1 OK!");
            break;
            
        case FP_STATE_ENROLL_WAIT2:
            /* 等待第2次按压（带倒计时） */
            elapsed = HAL_GetTick() - s_enroll_start_time;
            remain_sec = (ENROLL_TIMEOUT - elapsed) / 1000 + 1;
            
            /* 指纹图标 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 20, 8, U8G2_DRAW_ALL);
            
            /* 步骤提示 */
            tw = u8g2_GetUTF8Width(u8, "\xE5\x86\x8D\xE6\xAC\xA1\xE6\x8C\x89\xE5\x8E\x8B");  /* "再次按压" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 40, "\xE5\x86\x8D\xE6\xAC\xA1\xE6\x8C\x89\xE5\x8E\x8B");
            
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 15, 52, "Step 2/2: Press now");
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Timeout: %lus", remain_sec);
            u8g2_DrawStr(u8, 35, 60, s_draw_buffer);
            break;
            
        case FP_STATE_ENROLL_PROCESS2:
        case FP_STATE_ENROLL_MERGE:
            /* 处理第2次按压/合并模板 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawDisc(u8, 64, 20, 8, U8G2_DRAW_ALL);
            
            tw = u8g2_GetUTF8Width(u8, "\xE5\xA4\x84\xE7\x90\x86\xE4\xB8\xAD...");  /* "处理中..." */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 44, "\xE5\xA4\x84\xE7\x90\x86\xE4\xB8\xAD...");
            break;
            
        case FP_STATE_ENROLL_SUCCESS:
            elapsed = HAL_GetTick() - s_success_time;
            if (elapsed < SUCCESS_DISPLAY_DURATION) {
                /* 成功图标 */
                u8g2_DrawCircle(u8, 64, 20, 14, U8G2_DRAW_ALL);
                u8g2_DrawCircle(u8, 64, 20, 13, U8G2_DRAW_ALL);
                u8g2_DrawLine(u8, 57, 20, 61, 25);
                u8g2_DrawLine(u8, 61, 25, 71, 15);
                u8g2_DrawLine(u8, 57, 21, 61, 26);
                u8g2_DrawLine(u8, 61, 26, 71, 16);
                
                /* 成功文字 */
                tw = u8g2_GetUTF8Width(u8, "\xE5\xBD\x95\xE5\x85\xA5\xE6\x88\x90\xE5\x8A\x9F!");  /* "录入成功!" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 45, "\xE5\xBD\x95\xE5\x85\xA5\xE6\x88\x90\xE5\x8A\x9F!");
                
                /* 显示ID */
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                tw = u8g2_GetStrWidth(u8, s_message);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 58, s_message);
            }
            break;
            
        case FP_STATE_ENROLL_FAILED:
            elapsed = HAL_GetTick() - s_failure_time;
            if (elapsed < FAILURE_DISPLAY_DURATION) {
                /* 错误图标 */
                u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
                u8g2_DrawLine(u8, 57, 13, 71, 27);
                u8g2_DrawLine(u8, 71, 13, 57, 27);
                u8g2_DrawLine(u8, 58, 13, 72, 27);
                u8g2_DrawLine(u8, 72, 13, 58, 27);
                
                /* 错误文字 */
                tw = u8g2_GetUTF8Width(u8, "\xE5\xBD\x95\xE5\x85\xA5\xE5\xA4\xB1\xE8\xB4\xA5!");  /* "录入失败!" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 44, "\xE5\xBD\x95\xE5\x85\xA5\xE5\xA4\xB1\xE8\xB4\xA5!");
                
                /* 错误码 */
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                tw = u8g2_GetStrWidth(u8, s_message);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 54, s_message);
                
                /* 倒计时 */
                remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Return in %lus", remain_sec);
                u8g2_DrawStr(u8, 30, 62, s_draw_buffer);
            }
            break;
            
        case FP_STATE_ENROLL_TIMEOUT:
            elapsed = HAL_GetTick() - s_failure_time;
            if (elapsed < FAILURE_DISPLAY_DURATION) {
                /* 超时图标（沙漏） */
                u8g2_DrawFrame(u8, 60, 12, 8, 12);
                u8g2_DrawLine(u8, 58, 12, 69, 12);
                u8g2_DrawLine(u8, 58, 24, 69, 24);
                u8g2_DrawDisc(u8, 64, 22, 1, U8G2_DRAW_ALL);
                
                /* 超时文字 */
                tw = u8g2_GetUTF8Width(u8, "\xE8\xB6\x85\xE6\x97\xB6\xE6\x9C\xAA\xE6\x93\x8D\xE4\xBD\x9C");  /* "超时未操作" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 38, "\xE8\xB6\x85\xE6\x97\xB6\xE6\x9C\xAA\xE6\x93\x8D\xE4\xBD\x9C");
                
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                u8g2_DrawStr(u8, 30, 50, "No finger in 5s");
                
                /* 倒计时 */
                remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Return in %lus", remain_sec);
                u8g2_DrawStr(u8, 30, 62, s_draw_buffer);
            }
            break;
            
        case FP_STATE_NO_FINGERPRINT:
            elapsed = HAL_GetTick() - s_failure_time;
            if (elapsed < FAILURE_DISPLAY_DURATION) {
                /* 警告图标（感叹号） */
                u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
                u8g2_DrawBox(u8, 62, 13, 4, 9);  /* 感叹号上部 */
                u8g2_DrawBox(u8, 62, 24, 4, 3);  /* 感叹号下部 */
                
                /* 提示文字 */
                tw = u8g2_GetUTF8Width(u8, "\xE8\xAF\xB7\xE5\x85\x88\xE8\xAE\xBE\xE7\xBD\xAE\xE6\x8C\x87\xE7\xBA\xB9");  /* "请先设置指纹" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 38, "\xE8\xAF\xB7\xE5\x85\x88\xE8\xAE\xBE\xE7\xBD\xAE\xE6\x8C\x87\xE7\xBA\xB9");
                
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                u8g2_DrawStr(u8, 20, 50, "No fingerprint yet");
                
                /* 倒计时 */
                remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Return in %lus", remain_sec);
                u8g2_DrawStr(u8, 30, 62, s_draw_buffer);
            }
            break;
            
        /* ========== 查看模式界面 ========== */
        case FP_STATE_VIEW_LIST:
            /* 标题 */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE6\x8C\x87\xE7\xBA\xB9\xE5\x88\x97\xE8\xA1\xA8");  /* "指纹列表" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 12, "\xE6\x8C\x87\xE7\xBA\xB9\xE5\x88\x97\xE8\xA1\xA8");
            
            /* 显示指纹数量 */
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "\xE5\xB7\xB2\xE5\xBD\x95\xE5\x85\xA5: %u/%u", s_fingerprint_count, MAX_FINGERPRINT_NUM);  /* "已录入: X/10" */
            u8g2_DrawUTF8(u8, 10, 28, s_draw_buffer);
            
            /* 显示指纹ID（简化显示前6个，用户看到1-10） */
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            for (i = 0; i < s_fingerprint_count && i < 6; i++) {
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "ID %u", i + 1);  /* i=0显示为ID 1 */
                u8g2_DrawStr(u8, 10 + (i % 3) * 36, 42 + (i / 3) * 12, s_draw_buffer);
            }
            
            /* 底部提示 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 40, 63, "*:Back");
            break;
            
        /* ========== 删除指纹界面 ========== */
        case FP_STATE_DELETE_SELECT:
            /* 标题 */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE5\x88\xA0\xE9\x99\xA4\xE6\x8C\x87\xE7\xBA\xB9");  /* "删除指纹" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 12, "\xE5\x88\xA0\xE9\x99\xA4\xE6\x8C\x87\xE7\xBA\xB9");
            
            /* 显示当前选择的ID（用户看到1-10） */
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            if (s_delete_all_flag) {
                tw = u8g2_GetStrWidth(u8, "ALL");
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 36, "ALL");
            } else {
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "ID: %u", s_delete_id + 1);  /* 显示时+1 */
                tw = u8g2_GetStrWidth(u8, s_draw_buffer);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 36, s_draw_buffer);
            }
            
            /* 绘制选择框 */
            u8g2_DrawRFrame(u8, 30, 20, 68, 24, 4);
            
            /* 底部提示 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 5, 54, "UP/DN:Select #:OK *:Back");
            u8g2_DrawStr(u8, 20, 63, "0:Del ALL");
            break;
            
        case FP_STATE_DELETE_SUCCESS:
            /* 绘制成功图标 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawLine(u8, 57, 20, 61, 25);
            u8g2_DrawLine(u8, 61, 25, 71, 15);
            u8g2_DrawLine(u8, 58, 20, 62, 25);
            u8g2_DrawLine(u8, 62, 25, 72, 15);
            
            /* 成功消息 */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE5\x88\xA0\xE9\x99\xA4\xE6\x88\x90\xE5\x8A\x9F!");  /* "删除成功!" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 46, "\xE5\x88\xA0\xE9\x99\xA4\xE6\x88\x90\xE5\x8A\x9F!");
            
            /* 详细信息 */
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            tw = u8g2_GetStrWidth(u8, s_message);
            cx = (128 - tw) / 2;
            u8g2_DrawStr(u8, cx, 58, s_message);
            break;
            
        case FP_STATE_DELETE_FAILED:
            /* 绘制失败图标 */
            u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
            u8g2_DrawLine(u8, 57, 13, 71, 27);
            u8g2_DrawLine(u8, 71, 13, 57, 27);
            u8g2_DrawLine(u8, 58, 13, 72, 27);
            u8g2_DrawLine(u8, 72, 13, 58, 27);
            
            /* 失败消息 */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE5\x88\xA0\xE9\x99\xA4\xE5\xA4\xB1\xE8\xB4\xA5!");  /* "删除失败!" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 46, "\xE5\x88\xA0\xE9\x99\xA4\xE5\xA4\xB1\xE8\xB4\xA5!");
            
            /* 详细信息 */
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            tw = u8g2_GetStrWidth(u8, s_message);
            cx = (128 - tw) / 2;
            u8g2_DrawStr(u8, cx, 58, s_message);
            
            /* 倒计时 */
            elapsed = HAL_GetTick() - s_failure_time;
            remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Return in %lus", remain_sec);
            u8g2_DrawStr(u8, 28, 63, s_draw_buffer);
            break;
    }
    
    u8g2_SendBuffer(u8);
}

/**
 * @brief 获取当前状态
 */
FingerprintState_t FingerprintApp_GetState(void)
{
    return s_state;
}

/**
 * @brief 检查是否处于活动状态
 */
uint8_t FingerprintApp_IsActive(void)
{
    return (s_state != FP_STATE_IDLE);
}

/**
 * @brief 检查上次操作是否成功
 */
uint8_t FingerprintApp_WasSuccess(void)
{
    return s_was_success;
}

/**
 * @brief 检查是否处于全局锁定状态
 */
uint8_t FingerprintApp_IsLocked(void)
{
    /* 变量声明（C89标准要求在函数开头） */
    uint32_t elapsed = 0;
    
    if (s_verify_fail_count >= MAX_VERIFY_FAILURES) {
        elapsed = HAL_GetTick() - s_lock_start_time;
        if (elapsed < LOCKOUT_DURATION) {
            return 1;
        } else {
            s_verify_fail_count = 0;
            if (s_state == FP_STATE_LOCKED) {
                s_state = FP_STATE_IDLE;
            }
            return 0;
        }
    }
    return 0;
}

