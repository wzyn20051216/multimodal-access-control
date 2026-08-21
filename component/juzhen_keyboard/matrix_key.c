#include "matrix_key.h"

/* 行引脚数组 */
static const struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} row_pins[MATRIX_ROW_NUM] = {
    {ROW0_GPIO_PORT, ROW0_PIN},
    {ROW1_GPIO_PORT, ROW1_PIN},
    {ROW2_GPIO_PORT, ROW2_PIN},
    {ROW3_GPIO_PORT, ROW3_PIN},
};

/* 列引脚数组 */
static const struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} col_pins[MATRIX_COL_NUM] = {
    {COL0_GPIO_PORT, COL0_PIN},
    {COL1_GPIO_PORT, COL1_PIN},
    {COL2_GPIO_PORT, COL2_PIN},
    {COL3_GPIO_PORT, COL3_PIN},
};

/* 当前扫描状态缓存 */
static uint8_t key_state[MATRIX_ROW_NUM][MATRIX_COL_NUM] = {0};

/**
 * @brief 矩阵键盘GPIO初始化（基于HAL库）
 */
void MatrixKey_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};
    
    /* 确保GPIOE时钟已使能（通常在MX_GPIO_Init中已启用） */
    __HAL_RCC_GPIOE_CLK_ENABLE();
    
    /* 初始化行引脚为输出，默认高电平 */
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    
    for (uint8_t i = 0; i < MATRIX_ROW_NUM; i++) {
        GPIO_InitStruct.Pin = row_pins[i].pin;
        HAL_GPIO_Init(row_pins[i].port, &GPIO_InitStruct);
        HAL_GPIO_WritePin(row_pins[i].port, row_pins[i].pin, GPIO_PIN_SET);
    }
    
    /* 初始化列引脚为输入，上拉 */
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    
    for (uint8_t i = 0; i < MATRIX_COL_NUM; i++) {
        GPIO_InitStruct.Pin = col_pins[i].pin;
        HAL_GPIO_Init(col_pins[i].port, &GPIO_InitStruct);
    }
}

/**
 * @brief 扫描矩阵键盘（行扫描法，HAL库实现）
 * @param key_id 输出参数，返回按下的键ID
 * @return 1: 有按键按下, 0: 无按键按下
 */
uint8_t MatrixKey_Scan(uint16_t *key_id)
{
    uint8_t key_found = 0;
    
    /* 清空之前的状态 */
    for (uint8_t r = 0; r < MATRIX_ROW_NUM; r++) {
        for (uint8_t c = 0; c < MATRIX_COL_NUM; c++) {
            key_state[r][c] = 0;
        }
    }
    
    /* 遍历每一行 */
    for (uint8_t row = 0; row < MATRIX_ROW_NUM; row++) 
    {
        /* 1. 将当前行设为低电平 */
        HAL_GPIO_WritePin(row_pins[row].port, row_pins[row].pin, GPIO_PIN_RESET);
        
        /* 2. 短暂延时，等待电平稳定（使用HAL延时或简单循环）*/
        for (volatile uint16_t i = 0; i < 50; i++);
        
        /* 3. 读取每一列的状态 */
        for (uint8_t col = 0; col < MATRIX_COL_NUM; col++) 
        {
            GPIO_PinState state = HAL_GPIO_ReadPin(col_pins[col].port, col_pins[col].pin);
            
            /* 如果列为低电平，说明该位置按键被按下 */
            if (state == GPIO_PIN_RESET) 
            {
                key_state[row][col] = 1;
                *key_id = row * MATRIX_COL_NUM + col + 1;  // 计算key_id (1-16)
                key_found = 1;
            }
        }
        
        /* 4. 恢复当前行为高电平 */
        HAL_GPIO_WritePin(row_pins[row].port, row_pins[row].pin, GPIO_PIN_SET);
    }
    
    return key_found;
}

/**
 * @brief 根据key_id获取按键状态（供ebtn库调用）
 * @param key_id 键ID (1-16)
 * @return 1: 按下, 0: 未按下
 */
uint8_t MatrixKey_GetState(uint16_t key_id)
{
    if (key_id == 0 || key_id > MATRIX_ROW_NUM * MATRIX_COL_NUM) {
        return 0;  // 无效key_id
    }
    
    /* 计算行列索引 */
    uint8_t idx = key_id - 1;
    uint8_t row = idx / MATRIX_COL_NUM;
    uint8_t col = idx % MATRIX_COL_NUM;
    
    return key_state[row][col];
}

