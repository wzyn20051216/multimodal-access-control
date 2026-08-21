#ifndef USART_APP_H
#define USART_APP_H

#include "mydefine.h"
#include "usart.h"
// 前向声明MOTOR结构体，避免循环包含

// UART应用函数声明
int my_printf(UART_HandleTypeDef *huart, const char *format, ...);

void uart1_proc(void);
void uart_task(void);
void uart_app_init(void);
uint16_t uart_get_data(uint8_t* data, uint16_t size);
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size);
void uart_send_data(uint8_t* data, uint16_t size);

/* UART2 for ESP32 communication */
uint16_t uart2_get_data(uint8_t* data, uint16_t size);
void uart2_send_data(uint8_t* data, uint16_t size);
uint16_t uart2_available(void);

/* UART3 for NFC (XH3650) */
uint16_t uart3_get_data(uint8_t* data, uint16_t size);
void uart3_send_data(uint8_t* data, uint16_t size);
uint16_t uart3_available(void);

/**
 * @brief 一次性初始化串口与 AS608（日志USART1，通信USART6）
 * @note 内部调用 uart_app_init() 与 AS60x_Init(&huart6)
 */
void AS608_Init(void);
/**
 * @brief AS608 轮询测试（首次：读系统参数+采图），日志经 USART1 打印
 */
void AS608_TestPoll(void);

#endif
