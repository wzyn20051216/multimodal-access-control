#ifndef __MATRIX_KEY_H__
#define __MATRIX_KEY_H__

#include "stm32f4xx_hal.h"
#include <stdint.h>

/* 矩阵键盘配置 */
#define MATRIX_ROW_NUM  4  // 行数
#define MATRIX_COL_NUM  4  // 列数

/* 行引脚定义（输出） */
#define ROW0_GPIO_PORT  GPIOE
#define ROW0_PIN        GPIO_PIN_0
#define ROW1_GPIO_PORT  GPIOE
#define ROW1_PIN        GPIO_PIN_1
#define ROW2_GPIO_PORT  GPIOE
#define ROW2_PIN        GPIO_PIN_2
#define ROW3_GPIO_PORT  GPIOE
#define ROW3_PIN        GPIO_PIN_3

/* 列引脚定义（输入，上拉） */
#define COL0_GPIO_PORT  GPIOE
#define COL0_PIN        GPIO_PIN_4
#define COL1_GPIO_PORT  GPIOE
#define COL1_PIN        GPIO_PIN_5
#define COL2_GPIO_PORT  GPIOE
#define COL2_PIN        GPIO_PIN_6
#define COL3_GPIO_PORT  GPIOE
#define COL3_PIN        GPIO_PIN_7

/* 按键ID映射（与ebtn库对接）
   物理布局：
       COL0   COL1   COL2   COL3
   ROW0  1      2      3      ↑(UP)
   ROW1  4      5      6      ↓(DOWN)  
   ROW2  7      8      9      ←(LEFT)
   ROW3  *(返回) 0    #(确认) →(RIGHT)
*/
typedef enum {
    KEY_ID_NUM1  = 1,   // '1'
    KEY_ID_NUM2  = 2,   // '2'
    KEY_ID_NUM3  = 3,   // '3'
    KEY_ID_UP    = 4,   // 'A' (上移)
    KEY_ID_NUM4  = 5,   // '4'
    KEY_ID_NUM5  = 6,   // '5'
    KEY_ID_NUM6  = 7,   // '6'
    KEY_ID_DOWN  = 8,   // 'B' (下移)
    KEY_ID_NUM7  = 9,   // '7'
    KEY_ID_NUM8  = 10,  // '8'
    KEY_ID_NUM9  = 11,  // '9'
    KEY_ID_LEFT  = 12,  // 'C' (左移)
    KEY_ID_BACK  = 13,  // '*' (返回/取消)
    KEY_ID_NUM0  = 14,  // '0'
    KEY_ID_OK    = 15,  // '#' (确认/OK)
    KEY_ID_RIGHT = 16,  // 'D' (右移)
} MatrixKeyID;

/**
 * @brief 矩阵键盘GPIO初始化
 */
void MatrixKey_GPIO_Init(void);

/**
 * @brief 扫描矩阵键盘，获取按下的键ID
 * @param key_id 输出参数，返回按下的键ID（1-16），0表示无按键按下
 * @return 1: 有按键按下, 0: 无按键按下
 */
uint8_t MatrixKey_Scan(uint16_t *key_id);

/**
 * @brief 根据key_id获取按键状态（供ebtn库调用）
 * @param key_id 键ID (1-16)
 * @return 1: 按下, 0: 未按下
 */
uint8_t MatrixKey_GetState(uint16_t key_id);

#endif /* __MATRIX_KEY_H__ */

