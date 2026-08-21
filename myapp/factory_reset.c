#include "factory_reset.h"
#include "pin_unlock.h"
#include "as608.h"
#include "usart_app.h"
#include "key_app.h"
#include "usart.h"
#include "stm32f4xx_hal.h"
#include <string.h>
#include <stdio.h>

/* UTF-8 字符串 */
static const char STR_CONFIRM_TITLE[] = "\xE6\x81\xA2\xE5\xA4\x8D\xE5\x87\xBA\xE5\x8E\x82";  /* 恢复出厂 */
static const char STR_CONFIRM_MSG[] = "\xE7\xA1\xAE\xE8\xAE\xA4\xE6\x81\xA2\xE5\xA4\x8D\xE5\x87\xBA\xE5\x8E\x82\xE8\xAE\xBE\xE7\xBD\xAE\xEF\xBC\x9F";  /* 确认恢复出厂设置？ */
static const char STR_YES[] = "\xE6\x98\xAF";  /* 是 */
static const char STR_NO[] = "\xE5\x90\xA6";  /* 否 */
static const char STR_PROCESSING[] = "\xE6\xAD\xA3\xE5\x9C\xA8\xE6\x81\xA2\xE5\xA4\x8D...";  /* 正在恢复... */
static const char STR_SUCCESS[] = "\xE6\x81\xA2\xE5\xA4\x8D\xE6\x88\x90\xE5\x8A\x9F\xEF\xBC\x81";  /* 恢复成功！ */
static const char STR_FAILED[] = "\xE6\x81\xA2\xE5\xA4\x8D\xE5\xA4\xB1\xE8\xB4\xA5";  /* 恢复失败 */
static const char STR_CANCELLED[] = "\xE5\xB7\xB2\xE5\x8F\x96\xE6\xB6\x88";  /* 已取消 */

/* 全局状态 */
static FactoryResetState s_state = RESET_STATE_IDLE;
static uint8_t s_confirm_selection = 1;  // 0=是，1=否，默认选择"否"（安全）
static uint32_t s_result_show_time = 0;  // 结果显示时间

/* 外部变量 */
extern uint8_t g_ui_in_menu;

/* 初始化 */
void FactoryReset_Init(void) {
    s_state = RESET_STATE_IDLE;
    s_confirm_selection = 1;
    s_result_show_time = 0;
}

/* 启动恢复出厂设置流程 */
void FactoryReset_Start(void) {
    s_state = RESET_STATE_CONFIRM;
    s_confirm_selection = 1;  // 默认选择"否"
    g_ui_in_menu = 0;  // 退出菜单，进入恢复出厂界面
}

/* 取消恢复出厂设置 */
void FactoryReset_Cancel(void) {
    s_state = RESET_STATE_CANCELLED;
    s_result_show_time = HAL_GetTick();
}

/* 获取当前状态 */
FactoryResetState FactoryReset_GetState(void) {
    return s_state;
}

/* 执行恢复出厂操作 */
static void perform_factory_reset(void) {
    s_state = RESET_STATE_PROCESSING;
    
    uint8_t success = 1;
    
    /* 1. 清除所有指纹 */
    AS60x_Status ret = AS60x_EmptyDatabase();
    if (ret != AS60X_OK) {
        success = 0;
        my_printf(&huart1, "[FACTORY_RESET] 清除指纹失败: 0x%02X\r\n", ret);
    } else {
        my_printf(&huart1, "[FACTORY_RESET] 指纹清除成功\r\n");
    }
    
    /* 2. 重置PIN为默认密码 */
    if (success) {
        PinUnlock_ResetToDefault();
        my_printf(&huart1, "[FACTORY_RESET] PIN重置为默认\r\n");
    }
    
    /* 3. 清除NFC卡（如果有NFC模块的话，暂时注释）*/
    // TODO: 清除NFC卡数据
    // NfcApp_ClearAllCards();
    
    /* 设置结果状态 */
    if (success) {
        s_state = RESET_STATE_SUCCESS;
        my_printf(&huart1, "[FACTORY_RESET] 恢复出厂成功！\r\n");
    } else {
        s_state = RESET_STATE_FAILED;
        my_printf(&huart1, "[FACTORY_RESET] 恢复出厂失败！\r\n");
    }
    
    s_result_show_time = HAL_GetTick();
}

/* 处理按键事件 */
uint8_t FactoryReset_HandleKey(uint16_t key_id) {
    if (s_state == RESET_STATE_IDLE) {
        return 0;  // 不在恢复出厂界面
    }
    
    if (s_state == RESET_STATE_CONFIRM) {
        /* 确认界面：是/否选择 */
        if (key_id == KEY_ID_UP || key_id == KEY_ID_LEFT) {
            s_confirm_selection = (s_confirm_selection == 0) ? 1 : 0;
            return 1;
        } else if (key_id == KEY_ID_DOWN || key_id == KEY_ID_RIGHT) {
            s_confirm_selection = (s_confirm_selection == 0) ? 1 : 0;
            return 1;
        } else if (key_id == KEY_ID_OK) {
            if (s_confirm_selection == 0) {
                /* 选择"是"，进入PIN验证 */
                s_state = RESET_STATE_PIN_VERIFY;
                PinUnlock_Start(PIN_MODE_UNLOCK);  // 启动PIN验证
                return 1;
            } else {
                /* 选择"否"，取消 */
                FactoryReset_Cancel();
                return 1;
            }
        } else if (key_id == KEY_ID_BACK) {
            /* 返回键，取消 */
            FactoryReset_Cancel();
            return 1;
        }
    } else if (s_state == RESET_STATE_SUCCESS || 
               s_state == RESET_STATE_FAILED || 
               s_state == RESET_STATE_CANCELLED) {
        /* 结果显示界面：任意键返回 */
        if (key_id == KEY_ID_OK || key_id == KEY_ID_BACK) {
            // 成功：返回主界面；失败/取消：返回菜单
            if (s_state == RESET_STATE_SUCCESS) {
                g_ui_in_menu = 0;  // 恢复成功，返回主界面
            } else {
                g_ui_in_menu = 1;  // 失败或取消，返回菜单
            }
            s_state = RESET_STATE_IDLE;
            return 1;
        }
    }
    
    return 0;
}

/* 绘制UI */
void FactoryReset_Draw(u8g2_t* u8) {
    if (!u8 || s_state == RESET_STATE_IDLE) return;
    
    u8g2_ClearBuffer(u8);
    u8g2_SetDrawColor(u8, 1);
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
    
    if (s_state == RESET_STATE_CONFIRM) {
        /* === 确认界面 === */
        
        /* 标题 */
        int title_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_TITLE);
        u8g2_DrawUTF8(u8, (128 - title_w) / 2, 12, STR_CONFIRM_TITLE);
        
        /* 分隔线 */
        u8g2_DrawHLine(u8, 10, 16, 108);
        
        /* 提示信息 */
        int msg_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_MSG);
        u8g2_DrawUTF8(u8, (128 - msg_w) / 2, 32, STR_CONFIRM_MSG);
        
        /* 是/否按钮 */
        uint8_t btn_y = 45;
        uint8_t btn_w = 40;
        uint8_t btn_h = 16;
        uint8_t yes_x = 25;
        uint8_t no_x = 63;
        
        /* "是"按钮 */
        if (s_confirm_selection == 0) {
            /* 选中：反色 */
            u8g2_DrawRBox(u8, yes_x, btn_y, btn_w, btn_h, 3);
            u8g2_SetDrawColor(u8, 0);
            int yes_w = u8g2_GetUTF8Width(u8, STR_YES);
            u8g2_DrawUTF8(u8, yes_x + (btn_w - yes_w) / 2, btn_y + 12, STR_YES);
            u8g2_SetDrawColor(u8, 1);
        } else {
            /* 未选中：边框 */
            u8g2_DrawRFrame(u8, yes_x, btn_y, btn_w, btn_h, 3);
            int yes_w = u8g2_GetUTF8Width(u8, STR_YES);
            u8g2_DrawUTF8(u8, yes_x + (btn_w - yes_w) / 2, btn_y + 12, STR_YES);
        }
        
        /* "否"按钮 */
        if (s_confirm_selection == 1) {
            /* 选中：反色 */
            u8g2_DrawRBox(u8, no_x, btn_y, btn_w, btn_h, 3);
            u8g2_SetDrawColor(u8, 0);
            int no_w = u8g2_GetUTF8Width(u8, STR_NO);
            u8g2_DrawUTF8(u8, no_x + (btn_w - no_w) / 2, btn_y + 12, STR_NO);
            u8g2_SetDrawColor(u8, 1);
        } else {
            /* 未选中：边框 */
            u8g2_DrawRFrame(u8, no_x, btn_y, btn_w, btn_h, 3);
            int no_w = u8g2_GetUTF8Width(u8, STR_NO);
            u8g2_DrawUTF8(u8, no_x + (btn_w - no_w) / 2, btn_y + 12, STR_NO);
        }
        
    } else if (s_state == RESET_STATE_PIN_VERIFY) {
        /* === PIN验证界面（由PIN模块绘制）=== */
        return;  // 不绘制，交给PIN模块
        
    } else if (s_state == RESET_STATE_PROCESSING) {
        /* === 正在恢复界面 === */
        
        /* 标题 */
        int title_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_TITLE);
        u8g2_DrawUTF8(u8, (128 - title_w) / 2, 12, STR_CONFIRM_TITLE);
        
        /* 提示 */
        int msg_w = u8g2_GetUTF8Width(u8, STR_PROCESSING);
        u8g2_DrawUTF8(u8, (128 - msg_w) / 2, 35, STR_PROCESSING);
        
        /* 进度条动画 */
        uint8_t progress_y = 45;
        uint8_t progress_w = 80;
        uint8_t progress_x = (128 - progress_w) / 2;
        u8g2_DrawFrame(u8, progress_x, progress_y, progress_w, 8);
        
        /* 简单的动画效果（基于时间） */
        uint32_t now = HAL_GetTick();
        uint8_t anim_pos = (now / 100) % progress_w;
        u8g2_DrawBox(u8, progress_x + 2, progress_y + 2, anim_pos % (progress_w - 4), 4);
        
    } else if (s_state == RESET_STATE_SUCCESS) {
        /* === 成功界面 === */
        
        /* 标题 */
        int title_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_TITLE);
        u8g2_DrawUTF8(u8, (128 - title_w) / 2, 12, STR_CONFIRM_TITLE);
        
        /* 成功图标（大勾）*/
        u8g2_SetFont(u8, u8g2_font_open_iconic_check_4x_t);
        u8g2_DrawGlyph(u8, 48, 40, 64);  // ✓
        
        /* 成功消息 */
        u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
        int msg_w = u8g2_GetUTF8Width(u8, STR_SUCCESS);
        u8g2_DrawUTF8(u8, (128 - msg_w) / 2, 56, STR_SUCCESS);
        
    } else if (s_state == RESET_STATE_FAILED) {
        /* === 失败界面 === */
        
        /* 标题 */
        int title_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_TITLE);
        u8g2_DrawUTF8(u8, (128 - title_w) / 2, 12, STR_CONFIRM_TITLE);
        
        /* 失败图标（大叉）- 用圆圈+叉表示 */
        u8g2_DrawCircle(u8, 64, 32, 16, U8G2_DRAW_ALL);
        u8g2_DrawLine(u8, 54, 22, 74, 42);  // \ 
        u8g2_DrawLine(u8, 74, 22, 54, 42);  // /
        
        /* 失败消息 */
        u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
        int msg_w = u8g2_GetUTF8Width(u8, STR_FAILED);
        u8g2_DrawUTF8(u8, (128 - msg_w) / 2, 56, STR_FAILED);
        
    } else if (s_state == RESET_STATE_CANCELLED) {
        /* === 取消界面 === */
        
        /* 标题 */
        int title_w = u8g2_GetUTF8Width(u8, STR_CONFIRM_TITLE);
        u8g2_DrawUTF8(u8, (128 - title_w) / 2, 12, STR_CONFIRM_TITLE);
        
        /* 取消消息 */
        int msg_w = u8g2_GetUTF8Width(u8, STR_CANCELLED);
        u8g2_DrawUTF8(u8, (128 - msg_w) / 2, 35, STR_CANCELLED);
    }
    
    u8g2_SendBuffer(u8);
}

/* 任务循环（处理状态机） */
void FactoryReset_Task(void) {
    /* PIN验证状态处理 */
    if (s_state == RESET_STATE_PIN_VERIFY) {
        /* 检查PIN验证状态 */
        if (PinUnlock_GetState() == PIN_STATE_UNLOCK_SUCCESS) {
            /* PIN验证成功，执行恢复出厂 */
            my_printf(&huart1, "[FACTORY_RESET] PIN验证成功，开始恢复出厂\r\n");
            perform_factory_reset();
        } else if (PinUnlock_GetState() == PIN_STATE_IDLE) {
            /* PIN验证被取消或失败 */
            my_printf(&huart1, "[FACTORY_RESET] PIN验证取消\r\n");
            FactoryReset_Cancel();
        }
    }
    
    /* 结果显示超时自动返回 */
    if ((s_state == RESET_STATE_SUCCESS || 
         s_state == RESET_STATE_FAILED || 
         s_state == RESET_STATE_CANCELLED) && 
        s_result_show_time > 0) {
        if (HAL_GetTick() - s_result_show_time > 3000) {  // 3秒后自动返回
            // 成功：返回主界面；失败/取消：返回菜单
            if (s_state == RESET_STATE_SUCCESS) {
                g_ui_in_menu = 0;  // 恢复成功，返回主界面
            } else {
                g_ui_in_menu = 1;  // 失败或取消，返回菜单
            }
            s_state = RESET_STATE_IDLE;
            s_result_show_time = 0;
        }
    }
}

