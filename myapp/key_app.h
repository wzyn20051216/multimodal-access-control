#ifndef __KEY_APP_H__
#define __KEY_APP_H__

#include "mydefine.h"
#include "ebtn.h"
#include "matrix_key.h"  // 添加矩阵键盘头文件

uint8_t my_get_key_state(struct ebtn_btn *btn);
void my_handle_key_event(struct ebtn_btn *btn, ebtn_evt_t evt);
void Ebtn_init(void);

/* 全局UI状态 */
extern uint8_t g_ui_in_menu;     /* 0: 主界面, 1: 菜单页 */
extern uint8_t g_ui_focus_menu;  /* 焦点是否在菜单区 */

#endif
