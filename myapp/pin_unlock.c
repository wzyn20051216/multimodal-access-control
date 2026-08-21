#include "pin_unlock.h"
#include "stm32f4xx_hal.h"
#include <string.h>
#include <stdio.h>
#include "fusion_engine.h"  /* 融合决策引擎 */
#include "usart_app.h"
#include "usart.h"

/* 默认PIN码：111111 */
#define DEFAULT_PIN "111111"

/* 错误次数限制 */
#define MAX_UNLOCK_FAILURES  5
#define LOCKOUT_DURATION     60000UL
#define FAILURE_RESET_TIMEOUT 60000UL  /* 失败计数重置超时（60秒，无操作则清零）*/
#define SUCCESS_DISPLAY_DURATION  1000UL

/* PIN码存储 */
static char s_pin_saved[PIN_LENGTH + 1] = DEFAULT_PIN;

/* 运行时变量 */
static PinState_t s_state = PIN_STATE_IDLE;
static char s_pin_input[PIN_LENGTH + 1];
static uint8_t s_pin_length = 0;
static char s_pin_new[PIN_LENGTH + 1];

/* 错误次数和锁定相关 */
static uint8_t s_unlock_fail_count = 0;      /* 解锁失败次数计数器 */
static uint32_t s_lock_start_time = 0;       /* 锁定开始的时间戳（用于倒计时） */
static uint32_t s_last_unlock_attempt_time = 0; /* 上次尝试解锁的时间 */
static uint32_t s_success_time = 0;          /* 成功状态开始的时间戳（用于1秒后自动退出） */
static uint32_t s_failure_time = 0;          /* 失败状态开始的时间戳（用于2秒后自动退出） */
static uint8_t s_was_success = 0;            /* 标记上次操作是否成功 */
static uint8_t s_silent_mode = 0;            /* 静默模式（不显示成功提示） */

#define FAILURE_DISPLAY_DURATION  2000UL  /* 失败界面显示时长（2秒），之后自动返回菜单 */

/**
 * @brief 初始化PIN解锁模块
 */
void PinUnlock_Init(void)
{
    s_state = PIN_STATE_IDLE;
    s_pin_length = 0;
    s_unlock_fail_count = 0;
    s_lock_start_time = 0;
    s_success_time = 0;
    s_failure_time = 0;
    s_was_success = 0;
    s_silent_mode = 0;
    memset(s_pin_input, 0, sizeof(s_pin_input));
    memset(s_pin_new, 0, sizeof(s_pin_new));
    strcpy(s_pin_saved, DEFAULT_PIN);
}

/**
 * @brief 设置静默模式（不显示成功提示）
 * @param silent 1: 静默模式, 0: 正常模式
 */
void PinUnlock_SetSilentMode(uint8_t silent)
{
    s_silent_mode = silent;
}

/**
 * @brief 启动PIN解锁界面
 * @param mode 模式：PIN_MODE_UNLOCK（解锁）或 PIN_MODE_CHANGE（修改密码）
 */
void PinUnlock_Start(PinMode_t mode)
{
    uint32_t elapsed;
    
    s_pin_length = 0;
    s_was_success = 0;  /* 清除成功标记 */
    memset(s_pin_input, 0, sizeof(s_pin_input));
    memset(s_pin_new, 0, sizeof(s_pin_new));
    
    /* 检查是否处于全局锁定状态 */
    if (s_unlock_fail_count >= MAX_UNLOCK_FAILURES) {
        elapsed = HAL_GetTick() - s_lock_start_time;
        if (elapsed < LOCKOUT_DURATION) {
            /* 仍在锁定期内，直接进入锁定状态显示倒计时 */
            s_state = PIN_STATE_LOCKED;
            return;
        } else {
            /* 锁定期已过，自动解除锁定 */
            s_unlock_fail_count = 0;
        }
    }
    
    /* 根据模式进入对应的输入状态 */
    if (mode == PIN_MODE_UNLOCK) {
        s_state = PIN_STATE_UNLOCK_INPUT;
    } else {
        s_state = PIN_STATE_CHANGE_INPUT_OLD;// 输入旧密码
    }
}

/**
 * @brief 处理数字键输入
 * @param num 输入的数字（0-9）
 */
void PinUnlock_InputNumber(uint8_t num)
{
    /* 锁定状态下不接受输入 */
    if (s_state == PIN_STATE_LOCKED) {
        return;
    }
    
    /* 只有在输入状态才接受数字 */
    if (s_state != PIN_STATE_UNLOCK_INPUT && 
        s_state != PIN_STATE_CHANGE_INPUT_OLD &&
        s_state != PIN_STATE_CHANGE_INPUT_NEW &&
        s_state != PIN_STATE_CHANGE_INPUT_CONFIRM) {
        return;
    }
    
    /* 输入数字，未满6位时添加 */
    if (s_pin_length < PIN_LENGTH && num <= 9) {
        s_pin_input[s_pin_length] = '0' + num;
        s_pin_length++;
        s_pin_input[s_pin_length] = '\0';  /* 确保字符串终止 */
        
        /* 简化日志：只显示长度，不输出字符串内容（避免UART阻塞） */
        my_printf(&huart1, "[PIN] Input OK, len=%d\r\n", s_pin_length);
        
        /* 输入满6位后自动确认验证 */
        if (s_pin_length == PIN_LENGTH) {
            my_printf(&huart1, "[PIN] Full input, confirming...\r\n");
            PinUnlock_Confirm();
        }
    }
}

/**
 * @brief 删除最后一位输入
 */
void PinUnlock_Delete(void)
{
    /* 锁定状态下不接受删除操作 */
    if (s_state == PIN_STATE_LOCKED) {
        return;
    }
    
    /* 只有在输入状态才能删除 */
    if (s_state != PIN_STATE_UNLOCK_INPUT && 
        s_state != PIN_STATE_CHANGE_INPUT_OLD &&
        s_state != PIN_STATE_CHANGE_INPUT_NEW &&
        s_state != PIN_STATE_CHANGE_INPUT_CONFIRM) {
        return;
    }
    
    /* 删除最后一位 */
    if (s_pin_length > 0) {
        s_pin_length--;
        s_pin_input[s_pin_length] = 0;
    }
}

/**
 * @brief 确认输入（验证密码）
 */
void PinUnlock_Confirm(void)
{
    /* 锁定状态下不接受确认 */
    if (s_state == PIN_STATE_LOCKED) {
        return;
    }
    
    /* 必须输入满6位才能确认 */
    if (s_pin_length != PIN_LENGTH) {
        return;
    }
    
    /* 检查距离上次尝试的时间，如果超过超时时间，重置失败计数 */
    if (s_last_unlock_attempt_time > 0 && 
        (HAL_GetTick() - s_last_unlock_attempt_time) > FAILURE_RESET_TIMEOUT) {
        s_unlock_fail_count = 0;  /* 超时重置失败计数 */
    }
    
    /* 记录本次尝试时间 */
    s_last_unlock_attempt_time = HAL_GetTick();
    
    switch (s_state)
    {
        case PIN_STATE_UNLOCK_INPUT:
            /* 解锁模式：验证输入的密码 */
            if (strcmp(s_pin_input, s_pin_saved) == 0) {
                /* 密码正确 */
                s_unlock_fail_count = 0;  /* 重置失败计数 */
                s_last_unlock_attempt_time = 0;  /* 清除上次尝试时间 */
                s_was_success = 1;  /* 标记为成功 */
                
                /* 提交PIN认证成功到融合引擎 */
                FusionEngine_SubmitPIN(AUTH_RESULT_SUCCESS, 1.0f);
                
                if (s_silent_mode) {
                    /* 静默模式：不显示成功界面，快速退出 */
                    s_state = PIN_STATE_IDLE;
                    s_silent_mode = 0;  /* 重置静默模式 */
                    my_printf(&huart1, "[PIN] Silent OK\r\n");
                } else {
                    /* 正常模式：显示成功界面 */
                    s_state = PIN_STATE_UNLOCK_SUCCESS;
                    s_success_time = HAL_GetTick();  /* 记录成功时间，用于1秒后自动退出 */
                }
            } else {
                /* 密码错误：增加失败次数 */
                s_unlock_fail_count++;
                
                /* 提交PIN认证失败到融合引擎 */
                FusionEngine_SubmitPIN(AUTH_RESULT_FAILED, 0.8f);
                
                if (s_unlock_fail_count >= MAX_UNLOCK_FAILURES) {
                    /* 失败5次：进入锁定状态 */
                    s_state = PIN_STATE_LOCKED;
                    s_lock_start_time = HAL_GetTick();  /* 记录锁定开始时间 */
                } else {
                    /* 失败但未达5次：显示失败界面 */
                    s_state = PIN_STATE_UNLOCK_FAILED;
                    s_failure_time = HAL_GetTick();  /* 记录失败时间，用于2秒后自动退出 */
                }
            }
            break;
            
        case PIN_STATE_CHANGE_INPUT_OLD:
            /* 修改密码第1步：验证旧密码 */
            if (strcmp(s_pin_input, s_pin_saved) == 0) {
                /* 旧密码正确：进入输入新密码状态 */
                s_state = PIN_STATE_CHANGE_INPUT_NEW;
                s_pin_length = 0;
                memset(s_pin_input, 0, sizeof(s_pin_input));
            } else {
                /* 旧密码错误：显示错误界面 */
                s_state = PIN_STATE_CHANGE_OLD_WRONG;
                s_failure_time = HAL_GetTick();  /* 记录失败时间，用于2秒后自动退出 */
            }
            break;
            
        case PIN_STATE_CHANGE_INPUT_NEW:
            /* 修改密码第2步：保存新密码并进入确认 */
            strcpy(s_pin_new, s_pin_input);
            s_state = PIN_STATE_CHANGE_INPUT_CONFIRM;
            s_pin_length = 0;
            memset(s_pin_input, 0, sizeof(s_pin_input));
            break;
            
        case PIN_STATE_CHANGE_INPUT_CONFIRM:
            /* 修改密码第3步：确认新密码是否一致 */
            if (strcmp(s_pin_input, s_pin_new) == 0) {
                /* 两次输入一致：保存新密码 */
                strcpy(s_pin_saved, s_pin_new);
                s_state = PIN_STATE_CHANGE_SUCCESS;
                s_success_time = HAL_GetTick();  /* 记录成功时间，用于1秒后自动退出 */
                s_was_success = 1;  /* 标记为成功 */
            } else {
                /* 两次输入不一致：显示错误界面 */
                s_state = PIN_STATE_CHANGE_NOT_MATCH;
                s_failure_time = HAL_GetTick();  /* 记录失败时间，用于2秒后自动退出 */
            }
            break;
            
        default:
            break;
    }
}

/**
 * @brief 取消/返回操作
 */
void PinUnlock_Cancel(void)
{
    switch (s_state)
    {
        case PIN_STATE_UNLOCK_FAILED:
            /* 解锁失败界面：返回继续输入 */
            s_state = PIN_STATE_UNLOCK_INPUT;
            s_pin_length = 0;
            memset(s_pin_input, 0, sizeof(s_pin_input));
            break;
            
        case PIN_STATE_CHANGE_OLD_WRONG:
        case PIN_STATE_CHANGE_NOT_MATCH:
            /* 修改密码错误界面：返回重新输入旧密码 */
            s_state = PIN_STATE_CHANGE_INPUT_OLD;
            s_pin_length = 0;
            memset(s_pin_input, 0, sizeof(s_pin_input));
            memset(s_pin_new, 0, sizeof(s_pin_new));
            break;
            
        case PIN_STATE_UNLOCK_SUCCESS:
        case PIN_STATE_CHANGE_SUCCESS:
            /* 成功界面：退出到空闲状态（返回菜单） */
            s_state = PIN_STATE_IDLE;
            break;
            
        case PIN_STATE_LOCKED:
            /* 锁定界面：强制退出 */
            s_state = PIN_STATE_IDLE;
            break;
            
        default:
            /* 其他状态：直接退出 */
            s_state = PIN_STATE_IDLE;
            s_pin_length = 0;
            memset(s_pin_input, 0, sizeof(s_pin_input));
            memset(s_pin_new, 0, sizeof(s_pin_new));
            break;
    }
}

/**
 * @brief 绘制PIN解锁界面（美化版）
 * @param u8 u8g2显示对象指针
 */
void PinUnlock_Draw(u8g2_t* u8)
{
    char display[PIN_LENGTH + 1];  /* 密码显示缓冲区 */
    char msg[40];                  /* 消息缓冲区 */
    uint32_t elapsed;              /* 已经过的时间 */
    uint32_t remain_sec;           /* 剩余秒数 */
    u8g2_uint_t tw;                /* 文本宽度 */
    u8g2_uint_t cx;                /* 居中X坐标 */
    uint8_t i;
    uint8_t dx;                    /* 圆点X坐标 */
    
    if (!u8) return;
    
    u8g2_ClearBuffer(u8);
    u8g2_SetDrawColor(u8, 1);
    
    /* 生成密码显示字符串：已输入显示*，未输入显示- */
    for (i = 0; i < PIN_LENGTH; i++) {
        if (i < s_pin_length) {
            display[i] = '*';  /* 已输入：星号 */
        } else {
            display[i] = '-';  /* 未输入：横线 */
        }
    }
    display[PIN_LENGTH] = '\0';
    
    switch (s_state)
    {
        case PIN_STATE_IDLE:
            break;
            
        /* ========== 输入密码界面 ========== */
        case PIN_STATE_UNLOCK_INPUT:
        case PIN_STATE_CHANGE_INPUT_OLD:
        case PIN_STATE_CHANGE_INPUT_NEW:
        case PIN_STATE_CHANGE_INPUT_CONFIRM:
            /* 标题（居中显示） */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            if (s_state == PIN_STATE_UNLOCK_INPUT) {
                tw = u8g2_GetUTF8Width(u8, "\xE8\xBE\x93\xE5\x85\xA5\xE5\xAF\x86\xE7\xA0\x81");  /* "输入密码" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 14, "\xE8\xBE\x93\xE5\x85\xA5\xE5\xAF\x86\xE7\xA0\x81");
            } else if (s_state == PIN_STATE_CHANGE_INPUT_OLD) {
                tw = u8g2_GetUTF8Width(u8, "\xE8\xBE\x93\xE5\x85\xA5\xE6\x97\xA7\xE5\xAF\x86\xE7\xA0\x81");  /* "输入旧密码" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 14, "\xE8\xBE\x93\xE5\x85\xA5\xE6\x97\xA7\xE5\xAF\x86\xE7\xA0\x81");
            } else if (s_state == PIN_STATE_CHANGE_INPUT_NEW) {
                tw = u8g2_GetUTF8Width(u8, "\xE8\xBE\x93\xE5\x85\xA5\xE6\x96\xB0\xE5\xAF\x86\xE7\xA0\x81");  /* "输入新密码" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 14, "\xE8\xBE\x93\xE5\x85\xA5\xE6\x96\xB0\xE5\xAF\x86\xE7\xA0\x81");
            } else {
                tw = u8g2_GetUTF8Width(u8, "\xE7\xA1\xAE\xE8\xAE\xA4\xE6\x96\xB0\xE5\xAF\x86\xE7\xA0\x81");  /* "确认新密码" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 14, "\xE7\xA1\xAE\xE8\xAE\xA4\xE6\x96\xB0\xE5\xAF\x86\xE7\xA0\x81");
            }
            
            /* 密码输入框（圆角边框） */
            u8g2_DrawRFrame(u8, 10, 22, 108, 22, 3);
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            tw = u8g2_GetStrWidth(u8, display);
            cx = (128 - tw) / 2;
            u8g2_DrawStr(u8, cx, 38, display);
            
            /* 进度指示器（6个小圆点） */
            for (i = 0; i < PIN_LENGTH; i++) {
                dx = 34 + i * 10;
                if (i < s_pin_length) {
                    u8g2_DrawDisc(u8, dx, 52, 2, U8G2_DRAW_ALL);    /* 实心圆：已输入 */
                } else {
                    u8g2_DrawCircle(u8, dx, 52, 2, U8G2_DRAW_ALL);  /* 空心圆：未输入 */
                }
            }
            
            /* 底部操作提示 */
            u8g2_SetFont(u8, u8g2_font_5x7_tf);
            u8g2_DrawStr(u8, 15, 63, "*:Back  #:Confirm");
            break;
            
        /* ========== 成功界面（1秒后自动返回主界面） ========== */
        case PIN_STATE_UNLOCK_SUCCESS:
        case PIN_STATE_CHANGE_SUCCESS:
            /* 绘制成功图标（圆形+勾） */
            u8g2_DrawCircle(u8, 64, 24, 14, U8G2_DRAW_ALL);
            u8g2_DrawCircle(u8, 64, 24, 13, U8G2_DRAW_ALL);
            u8g2_DrawLine(u8, 57, 24, 61, 29);  /* 勾的短边 */
            u8g2_DrawLine(u8, 61, 29, 71, 19);  /* 勾的长边 */
            u8g2_DrawLine(u8, 57, 25, 61, 30);  /* 加粗 */
            u8g2_DrawLine(u8, 61, 30, 71, 20);  /* 加粗 */
            
            /* 成功文字（居中显示） - 根据融合决策动态显示 */
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            if (s_state == PIN_STATE_UNLOCK_SUCCESS) {
                FusionDecision_t decision = FusionEngine_GetDecision();
                float fusion_score = FusionEngine_GetScore();
                const char* msg;
                
                if (decision == DECISION_GRANT) {
                    msg = "\xE6\x8E\x88\xE6\x9D\x83\xE9\x80\x9A\xE8\xBF\x87!";  /* "授权通过!" */
                } else if (decision == DECISION_DENY && fusion_score >= 0.90f) {
                    msg = "\xE8\xAF\xB7\xE6\x8C\x89\xE6\x8C\x87\xE7\xBA\xB9";  /* "请按指纹" */
                } else if (decision == DECISION_DENY) {
                    msg = "\xE8\xAE\xA4\xE8\xAF\x81\xE5\xA4\xB1\xE8\xB4\xA5!";  /* "认证失败!" */
                } else {
                    msg = "\xE7\xBB\xA7\xE7\xBB\xAD\xE8\xAE\xA4\xE8\xAF\x81";  /* "继续认证" */
                }
                
                tw = u8g2_GetUTF8Width(u8, msg);
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 52, msg);
                
                /* 显示融合分数和决策状态 */
                /* 只显示正向分数[0.0, 1.0]，负数显示为0 */
                int score_percent = (fusion_score > 0.0f) ? (int)(fusion_score * 100.0f) : 0;
                
                /* 显示决策图标和百分比（底部居中） */
                u8g2_SetFont(u8, u8g2_font_6x10_tf);
                char fusion_str[16];
                const char* decision_icon = (decision == DECISION_GRANT) ? "OK" : 
                                           (decision == DECISION_DENY) ? "NO" : "->";
                snprintf(fusion_str, sizeof(fusion_str), "%s %d%%", decision_icon, score_percent);
                tw = u8g2_GetStrWidth(u8, fusion_str);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 62, fusion_str);
            } else {
                tw = u8g2_GetUTF8Width(u8, "\xE4\xBF\xAE\xE6\x94\xB9\xE6\x88\x90\xE5\x8A\x9F!");  /* "修改成功!" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 52, "\xE4\xBF\xAE\xE6\x94\xB9\xE6\x88\x90\xE5\x8A\x9F!");
            }
            break;
            
        /* ========== 失败界面（2秒后自动返回二级菜单） ========== */
        case PIN_STATE_UNLOCK_FAILED:
        case PIN_STATE_CHANGE_OLD_WRONG:
        case PIN_STATE_CHANGE_NOT_MATCH:
            elapsed = HAL_GetTick() - s_failure_time;
            if (elapsed >= FAILURE_DISPLAY_DURATION) {
                /* 2秒时间到：自动退出 */
                s_state = PIN_STATE_IDLE;
            } else {
                /* 绘制错误图标（圆形+叉） */
                u8g2_DrawCircle(u8, 64, 20, 12, U8G2_DRAW_ALL);
                u8g2_DrawLine(u8, 57, 13, 71, 27);  /* 叉的第一笔 */
                u8g2_DrawLine(u8, 71, 13, 57, 27);  /* 叉的第二笔 */
                u8g2_DrawLine(u8, 58, 13, 72, 27);  /* 加粗 */
                u8g2_DrawLine(u8, 72, 13, 58, 27);  /* 加粗 */
                
                /* 错误文字（居中显示） */
                u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
                if (s_state == PIN_STATE_UNLOCK_FAILED) {
                    snprintf(msg, sizeof(msg), "\xE5\xAF\x86\xE7\xA0\x81\xE9\x94\x99\xE8\xAF\xAF! (%u/%u)", s_unlock_fail_count, MAX_UNLOCK_FAILURES);  /* "密码错误! (X/5)" */
                    tw = u8g2_GetUTF8Width(u8, msg);
                    cx = (128 - tw) / 2;
                    u8g2_DrawUTF8(u8, cx, 44, msg);
                } else if (s_state == PIN_STATE_CHANGE_OLD_WRONG) {
                    tw = u8g2_GetUTF8Width(u8, "\xE6\x97\xA7\xE5\xAF\x86\xE7\xA0\x81\xE9\x94\x99\xE8\xAF\xAF!");  /* "旧密码错误!" */
                    cx = (128 - tw) / 2;
                    u8g2_DrawUTF8(u8, cx, 44, "\xE6\x97\xA7\xE5\xAF\x86\xE7\xA0\x81\xE9\x94\x99\xE8\xAF\xAF!");
                } else {
                    tw = u8g2_GetUTF8Width(u8, "\xE4\xB8\xA4\xE6\xAC\xA1\xE5\xAF\x86\xE7\xA0\x81\xE4\xB8\x8D\xE4\xB8\x80\xE8\x87\xB4");  /* "两次密码不一致" */
                    cx = (128 - tw) / 2;
                    u8g2_DrawUTF8(u8, cx, 44, "\xE4\xB8\xA4\xE6\xAC\xA1\xE5\xAF\x86\xE7\xA0\x81\xE4\xB8\x8D\xE4\xB8\x80\xE8\x87\xB4");
                }
                
                /* 底部倒计时提示 */
                remain_sec = (FAILURE_DISPLAY_DURATION - elapsed) / 1000 + 1;
                u8g2_SetFont(u8, u8g2_font_5x7_tf);
                snprintf(msg, sizeof(msg), "Auto return in %lus", remain_sec);
                u8g2_DrawStr(u8, 20, 63, msg);
            }
            break;
            
        /* ========== 锁定界面（密码错误5次，锁定1分钟） ========== */
        case PIN_STATE_LOCKED:
            elapsed = HAL_GetTick() - s_lock_start_time;
            if (elapsed >= LOCKOUT_DURATION) {
                /* 锁定时间到：自动解除锁定并退出 */
                s_state = PIN_STATE_IDLE;
                s_unlock_fail_count = 0;
            } else {
                /* 绘制锁定图标（锁头） */
                u8g2_DrawRFrame(u8, 56, 22, 16, 12, 2);  /* 锁体 */
                u8g2_DrawFrame(u8, 60, 15, 8, 8);        /* 锁梁 */
                u8g2_DrawDisc(u8, 64, 27, 2, U8G2_DRAW_ALL);  /* 锁孔 */
                
                /* "已锁定"文字（居中） */
                remain_sec = (LOCKOUT_DURATION - elapsed) / 1000;
                u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
                tw = u8g2_GetUTF8Width(u8, "\xE5\xB7\xB2\xE9\x94\x81\xE5\xAE\x9A");  /* "已锁定" */
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 46, "\xE5\xB7\xB2\xE9\x94\x81\xE5\xAE\x9A");
                
                /* 剩余时间倒计时（MM:SS格式） */
                u8g2_SetFont(u8, u8g2_font_10x20_tf);
                snprintf(msg, sizeof(msg), "%02lu:%02lu", remain_sec / 60, remain_sec % 60);
                tw = u8g2_GetStrWidth(u8, msg);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 62, msg);
            }
            break;
    }
    
    u8g2_SendBuffer(u8);
}

/**
 * @brief 获取当前状态
 * @return 当前PIN解锁状态
 */
PinState_t PinUnlock_GetState(void)
{
    return s_state;
}

/**
 * @brief 检查是否处于活动状态
 * @return 1: 活动中, 0: 空闲
 */
uint8_t PinUnlock_IsActive(void)
{
    return (s_state != PIN_STATE_IDLE);
}

/**
 * @brief 检查上次操作是否成功
 * @return 1: 上次操作成功, 0: 失败或其他状态
 */
uint8_t PinUnlock_WasSuccess(void)
{
    return s_was_success;
}

/**
 * @brief 检查是否处于全局锁定状态
 * @return 1: 已锁定, 0: 未锁定
 */
uint8_t PinUnlock_IsLocked(void)
{
    uint32_t elapsed;
    
    /* 检查失败次数是否达到锁定条件 */
    if (s_unlock_fail_count >= MAX_UNLOCK_FAILURES) {
        elapsed = HAL_GetTick() - s_lock_start_time;
        if (elapsed < LOCKOUT_DURATION) {
            return 1;  /* 仍在锁定期内 */
        } else {
            /* 锁定期已过，自动解除锁定 */
            s_unlock_fail_count = 0;
            if (s_state == PIN_STATE_LOCKED) {
                s_state = PIN_STATE_IDLE;
            }
            return 0;
        }
    }
    return 0;
}

/**
 * @brief 重置PIN为默认密码（用于恢复出厂设置）
 */
void PinUnlock_ResetToDefault(void)
{
    strcpy(s_pin_saved, DEFAULT_PIN);
    s_unlock_fail_count = 0;
    s_lock_start_time = 0;
    s_last_unlock_attempt_time = 0;
    s_state = PIN_STATE_IDLE;
}
