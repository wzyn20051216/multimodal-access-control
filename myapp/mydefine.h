#ifndef MYDEFINE_H
#define MYDEFINE_H
#include "scheduler.h"
#include "main.h"
#include "gpio.h"
#include "string.h"
#include "stdio.h"
#include "stdarg.h"
#include <stdbool.h>
#include <stdint.h>
#include "ringbuffer.h"
#include "oled.h"
#include "oled_app.h"
#include "oled_driver.h"
#include "u8g2.h"

#include "i2c.h"
#include "key_app.h"
#include "ebtn.h"
#include "tim.h"
#include "my_logo.h"
#include "zhiwen.h"
#include "as608.h"
#include "usart_app.h"
#include "pin_unlock.h"
#include "menu_app.h"
#include "fingerprint_app.h"
#include "nfc_app.h"
#include "xh3650.h"
#include "fusion_engine.h"
#include "uart_protocol.h"
// 核心通信组件

extern UART_HandleTypeDef huart1;  // 用于发送数据到电脑
extern UART_HandleTypeDef huart2;  // AS608指纹模块
extern UART_HandleTypeDef huart3;  // NFC模块（XH3650）
extern UART_HandleTypeDef huart6;  // AS608指纹模块
extern DMA_HandleTypeDef hdma_usart1_rx;
/*串口1 环形缓存区 */
extern uint8_t uart1_rx_dma_buffer[128]; // 用于存储接收到的数据
extern struct rt_ringbuffer uart1_ringbuffer; // 用于存储接收到的数据
extern uint8_t ringbuffer1_pool[128];
/*串口6 环形缓存区 */
extern uint8_t uart6_rx_dma_buffer[128]; // 用于存储接收到的数据
extern struct rt_ringbuffer uart6_ringbuffer; // 用于存储接收到的数据
extern uint8_t ringbuffer6_pool[128];

/*串口3 环形缓存区（NFC专用）*/
extern uint8_t uart3_rx_dma_buffer[128];
extern struct rt_ringbuffer uart3_ringbuffer;
extern uint8_t ringbuffer3_pool[128];

#endif /* MYDEFINE_H */










