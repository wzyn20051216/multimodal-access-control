#ifndef __MENU_APP_H__
#define __MENU_APP_H__
#include <stdint.h>
#include "u8g2.h"
#include "matrix_key.h"  // 使用矩阵按键ID定义

/* 注意：KEY_ID_xxx 已在 matrix_key.h 中定义
   矩阵键盘布局：
       COL0   COL1   COL2   COL3
   ROW0  1      2      3      ↑(KEY_ID_UP=4)
   ROW1  4      5      6      ↓(KEY_ID_DOWN=8)  
   ROW2  7      8      9      ←(KEY_ID_LEFT=12)
   ROW3  *(返回) 0    #(确认) →(KEY_ID_RIGHT=16)
        BACK=13      OK=15
*/

/* 菜单初始化：设置条目与焦点 */
void menu_init(void);

/* 处理按键：单图标轮播
 * 返回值：0=未消耗（无动作或无视），1=已处理
 * 说明：LEFT/UP 上一个；RIGHT/DOWN 下一个；OK 进入（目前占位，不切换界面）；BACK 退出（返回1，实际退出由外部将 g_ui_in_menu=0）
 */
uint8_t menu_handle_click(uint16_t key_id);

/* 绘制当前菜单项（单图标+标签居中）
 * 要求：调用前确保 g_ui_in_menu 为真，且提供已初始化的 u8g2
 */
void menu_draw_current(u8g2_t* u8);

/* 更新菜单动画状态（应由 UI 任务定期调用，例如每 20ms）
 * 返回值：1=动画进行中，0=动画结束或无动画
 */
uint8_t menu_update_animation(void);

/* 可选：获取当前焦点索引与总数 */
uint8_t menu_get_focus(void);
uint8_t menu_get_count(void);


uint8_t menu_is_at_root(void);

/* 检查NFC PIN验证结果（用于NFC录入） */
void Menu_CheckNFCPINResult(void);

#endif
