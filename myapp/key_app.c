#include "key_app.h"
#include "gpio.h"
#include "menu_app.h"
#include "stm32f4xx_hal.h"
#include "pin_unlock.h"
#include "fingerprint_app.h"
#include "factory_reset.h"
#include "nfc_app.h"

/* 全局UI状态 */
uint8_t g_ui_in_menu = 0;     /* 0: 主界面, 1: 菜单页 */
uint8_t g_ui_focus_menu = 0;  /* 焦点是否在菜单区 */

/* 按键参数配置 */
const ebtn_btn_param_t key_param_normal = EBTN_PARAMS_INIT(
    10,    // 按下消抖 10ms
    10,    // 释放消抖 10ms
    20,    // 最短按下时间 20ms
    400,   // 长按阈值 400ms
    200,   // 多击间隔 200ms
    0,     // 禁用长按保持事件
    1      // 仅识别单击
);

/* 静态按键列表（矩阵键盘16个按键）
   布局：
       COL0   COL1   COL2   COL3
   ROW0  1      2      3      ↑
   ROW1  4      5      6      ↓  
   ROW2  7      8      9      ←
   ROW3  *      0      #      →
*/
ebtn_btn_t static_buttons[] = {
    EBTN_BUTTON_INIT(KEY_ID_NUM1,  &key_param_normal),  // 1
    EBTN_BUTTON_INIT(KEY_ID_NUM2,  &key_param_normal),  // 2
    EBTN_BUTTON_INIT(KEY_ID_NUM3,  &key_param_normal),  // 3
    EBTN_BUTTON_INIT(KEY_ID_UP,    &key_param_normal),  // A (上)
    EBTN_BUTTON_INIT(KEY_ID_NUM4,  &key_param_normal),  // 4
    EBTN_BUTTON_INIT(KEY_ID_NUM5,  &key_param_normal),  // 5
    EBTN_BUTTON_INIT(KEY_ID_NUM6,  &key_param_normal),  // 6
    EBTN_BUTTON_INIT(KEY_ID_DOWN,  &key_param_normal),  // B (下)
    EBTN_BUTTON_INIT(KEY_ID_NUM7,  &key_param_normal),  // 7
    EBTN_BUTTON_INIT(KEY_ID_NUM8,  &key_param_normal),  // 8
    EBTN_BUTTON_INIT(KEY_ID_NUM9,  &key_param_normal),  // 9
    EBTN_BUTTON_INIT(KEY_ID_LEFT,  &key_param_normal),  // C (左)
    EBTN_BUTTON_INIT(KEY_ID_BACK,  &key_param_normal),  // * (返回)
    EBTN_BUTTON_INIT(KEY_ID_NUM0,  &key_param_normal),  // 0
    EBTN_BUTTON_INIT(KEY_ID_OK,    &key_param_normal),  // # (确认)
    EBTN_BUTTON_INIT(KEY_ID_RIGHT, &key_param_normal),  // D (右)
};

/* 获取按键状态（改为调用矩阵键盘驱动）
   这个函数会被ebtn库周期性调用 */
uint8_t my_get_key_state(struct ebtn_btn *btn) 
{
    /* 先扫描整个矩阵键盘，更新状态 */
    uint16_t pressed_key_id = 0;
    MatrixKey_Scan(&pressed_key_id);
    
    /* 返回当前按键的状态 */
    return MatrixKey_GetState(btn->key_id);
}

/* 按键事件处理回调 */
void my_handle_key_event(struct ebtn_btn *btn, ebtn_evt_t evt) 
{
    uint16_t key_id = btn->key_id;
    uint16_t click_cnt = ebtn_click_get_count(btn);

    switch (evt) 
    {
        case EBTN_EVT_ONPRESS:
            // 按下阶段不执行动作，避免误触
            break;

        case EBTN_EVT_ONRELEASE:
            // 检查是否在PIN解锁界面
            if (PinUnlock_IsActive()) 
            {
                
                // PIN解锁界面处理
                if (key_id >= KEY_ID_NUM1 && key_id <= KEY_ID_NUM9) {
                    // 数字键 1-9
                    uint8_t num = (key_id == KEY_ID_NUM1) ? 1 :
                                  (key_id == KEY_ID_NUM2) ? 2 :
                                  (key_id == KEY_ID_NUM3) ? 3 :
                                  (key_id == KEY_ID_NUM4) ? 4 :
                                  (key_id == KEY_ID_NUM5) ? 5 :
                                  (key_id == KEY_ID_NUM6) ? 6 :
                                  (key_id == KEY_ID_NUM7) ? 7 :
                                  (key_id == KEY_ID_NUM8) ? 8 : 9;
                    PinUnlock_InputNumber(num);
                } 
                else if (key_id == KEY_ID_NUM0) {
                    // 数字键 0
                    PinUnlock_InputNumber(0);
                }
                else if (key_id == KEY_ID_OK) {
                    // 确认键
                    PinUnlock_Confirm();
                }
                else if (key_id == KEY_ID_BACK) {
                    // 返回/取消键
                    PinUnlock_Cancel();
                }
                else if (key_id == KEY_ID_LEFT || key_id == KEY_ID_RIGHT) {
                    // 左右键可以用作删除（可选）
                    PinUnlock_Delete();
                }
                return; // PIN界面优先，不处理其他逻辑
            }
            
            // 检查是否在恢复出厂设置界面
            if (FactoryReset_GetState() != RESET_STATE_IDLE)
            {
                // 恢复出厂设置界面处理
                if (FactoryReset_HandleKey(key_id)) {
                    return;  // 已处理，不继续
                }
            }
            
            // 检查是否在指纹应用界面
            if (FingerprintApp_IsActive())
            {
                FingerprintState_t fp_state = FingerprintApp_GetState();
                
                // 删除指纹界面按键处理
                if (fp_state == FP_STATE_DELETE_SELECT)
                {
                    uint16_t del_id = 0;
                    uint8_t del_all = 0;
                    FingerprintApp_GetDeleteState(&del_id, &del_all);
                    
                    if (key_id == KEY_ID_UP) {
                        // 上键：选择上一个ID（内部ID范围0-9）
                        if (del_all) {
                            FingerprintApp_SetDeleteState(9, 0);  // 从最大值开始（ID 9，显示为10）
                        } else if (del_id > 0) {
                            FingerprintApp_SetDeleteState(del_id - 1, 0);
                        } else {
                            FingerprintApp_SetDeleteState(0, 1);  // 回到删除全部
                        }
                    } else if (key_id == KEY_ID_DOWN) {
                        // 下键：选择下一个ID（内部ID范围0-9）
                        if (del_all) {
                            FingerprintApp_SetDeleteState(0, 0);  // 从ID 0开始（显示为1）
                        } else if (del_id < 9) {
                            FingerprintApp_SetDeleteState(del_id + 1, 0);
                        } else {
                            FingerprintApp_SetDeleteState(0, 1);  // 回到删除全部
                        }
                    } else if (key_id == KEY_ID_NUM0) {
                        // 0键：直接选择删除全部
                        FingerprintApp_SetDeleteState(0, 1);
                    } else if (key_id == KEY_ID_OK) {
                        // 确认删除
                        FingerprintApp_ConfirmDelete();
                    } else if (key_id == KEY_ID_BACK) {
                        // 取消
                        FingerprintApp_Cancel();
                    }
                }
                // 查看指纹列表界面按键处理
                else if (fp_state == FP_STATE_VIEW_LIST)
                {
                    if (key_id == KEY_ID_BACK)
                    {
                        FingerprintApp_Cancel();
                    }
                }
                // 其他指纹界面（只响应返回键）
                else
                {
                    if (key_id == KEY_ID_BACK)
                    {
                        FingerprintApp_Cancel();
                    }
                }
                return;  // 指纹界面优先，不处理其他逻辑
            }
            
            // 检查是否在NFC应用界面
            if (NfcApp_IsActive())
            {
                // NFC界面只响应返回键
                if (key_id == KEY_ID_BACK)
                {
                    NfcApp_Cancel();
                }
                return;  // NFC界面优先，不处理其他逻辑
            }
            
            if (g_ui_in_menu) 
            {
                // 保存当前菜单深度，用于判断是否需要退出
                uint8_t was_at_root = menu_is_at_root();
                
                // 菜单模式：转发给 menu_app 处理
                menu_handle_click(key_id);
                
                // 只有在调用前就已经在一级菜单时按返回键，才退出菜单
                if (key_id == KEY_ID_BACK && was_at_root) {
                    g_ui_in_menu = 0;
                }
            } 
            else 
            {
                // 主界面模式
                if (key_id == KEY_ID_OK) {
                    // 按 OK(#) 进入菜单
                    g_ui_in_menu = 1;
                    menu_init();
                }
                // TODO: 数字键在主界面可以触发快捷功能
                // 例如：连续输入数字直接进入PIN解锁界面
            }
            break;

        case EBTN_EVT_ONCLICK:
            // 统一在 ONRELEASE 处理，避免重复响应
            (void)click_cnt;
            break;

        case EBTN_EVT_KEEPALIVE:
            // 未启用长按保持事件
            break;

        default:
            break;
    }
}

/* ebtn 初始化 */
void Ebtn_init(void) 
{
    int init_ok = ebtn_init(
        static_buttons,
        EBTN_ARRAY_SIZE(static_buttons),
        NULL,    // 无组合按键
        NULL,    // 组合按键数量为0
        my_get_key_state,
        my_handle_key_event
    );
    (void)init_ok;
    
    // 初始化PIN解锁模块
    PinUnlock_Init();
    
    // 初始化指纹应用模块
    FingerprintApp_Init();
}
