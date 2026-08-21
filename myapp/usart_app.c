#include "usart_app.h"
#include "main.h"
#include "usart.h"
#include "ringbuffer.h"
#include "string.h"
#include "stdio.h"
#include "stdarg.h"
#include "as608.h"

/*串口1 环形缓存区 */
uint8_t uart1_rx_dma_buffer[128]; // 用于存储接收到的数据
struct rt_ringbuffer uart1_ringbuffer; // 用于存储接收到的数据
uint8_t ringbuffer1_pool[128];

/*串口6 环形缓存区 */
uint8_t uart6_rx_dma_buffer[128]; // 用于存储接收到的数据
struct rt_ringbuffer uart6_ringbuffer; // 用于存储接收到的数据
uint8_t ringbuffer6_pool[128];

/*串口2 环形缓存区（ESP32通信专用）*/
uint8_t uart2_rx_dma_buffer[128];
struct rt_ringbuffer uart2_ringbuffer;
uint8_t ringbuffer2_pool[128];

/*串口3 环形缓存区（NFC专用）*/
uint8_t uart3_rx_dma_buffer[128]; // 用于存储接收到的数据
struct rt_ringbuffer uart3_ringbuffer; // 用于存储接收到的数据
uint8_t ringbuffer3_pool[128];


int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 0xFFFF);
    return ch;
}


int my_printf(UART_HandleTypeDef *huart, const char *format, ...)
{
	char buffer[512]; // 临时存储格式化后的字符串
	va_list arg;      // 可变参数列表
	int len;          // 格式化字符串长度

	va_start(arg, format);
	// 安全地格式化字符串到 buffer
	len = vsnprintf(buffer, sizeof(buffer), format, arg);
	va_end(arg);

	// 通过 HAL 库发送 buffer 中的数据
	HAL_UART_Transmit(huart, (uint8_t *)buffer, (uint16_t)len, 0xFF);
	return len;
}

/**
 * @brief UART DMA接收完成或空闲事件回调函数
 * @param huart UART句柄
 * @param Size 指示此事件中当前DMA已经成功传输了多少字节的数据
 * @retval None
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART1)
    {
        HAL_UART_DMAStop(huart);
        if (Size > 0 && Size <= sizeof(uart1_rx_dma_buffer)) {
            rt_ringbuffer_put(&uart1_ringbuffer, uart1_rx_dma_buffer, Size);
        }
        memset(uart1_rx_dma_buffer, 0, sizeof(uart1_rx_dma_buffer));
        HAL_UARTEx_ReceiveToIdle_DMA(&huart1, uart1_rx_dma_buffer, sizeof(uart1_rx_dma_buffer));
    }
    else if (huart->Instance == USART2)
    {
        HAL_UART_DMAStop(huart);
        if (Size > 0 && Size <= sizeof(uart2_rx_dma_buffer)) {
            rt_ringbuffer_put(&uart2_ringbuffer, uart2_rx_dma_buffer, Size);
        }
        memset(uart2_rx_dma_buffer, 0, sizeof(uart2_rx_dma_buffer));
        HAL_UARTEx_ReceiveToIdle_DMA(&huart2, uart2_rx_dma_buffer, sizeof(uart2_rx_dma_buffer));
    }
    else if (huart->Instance == USART6)
    {
        HAL_UART_DMAStop(huart);
        if (Size > 0 && Size <= sizeof(uart6_rx_dma_buffer)) {
            rt_ringbuffer_put(&uart6_ringbuffer, uart6_rx_dma_buffer, Size);
        }
        memset(uart6_rx_dma_buffer, 0, sizeof(uart6_rx_dma_buffer));
        HAL_UARTEx_ReceiveToIdle_DMA(&huart6, uart6_rx_dma_buffer, sizeof(uart6_rx_dma_buffer));
    }
    else if (huart->Instance == USART3)
    {
        HAL_UART_DMAStop(huart);
        if (Size > 0 && Size <= sizeof(uart3_rx_dma_buffer)) {
            rt_ringbuffer_put(&uart3_ringbuffer, uart3_rx_dma_buffer, Size);
        }
        memset(uart3_rx_dma_buffer, 0, sizeof(uart3_rx_dma_buffer));
        HAL_UARTEx_ReceiveToIdle_DMA(&huart3, uart3_rx_dma_buffer, sizeof(uart3_rx_dma_buffer));
    }
}

void uart_task(void)
{
}

/**
 * @brief UART应用初始化函数
 * @param None
 * @retval None
 */
void uart_app_init(void)
{
    // 初始化UART1环形缓冲区（调试日志）
    rt_ringbuffer_init(&uart1_ringbuffer, ringbuffer1_pool, sizeof(ringbuffer1_pool));
    HAL_UARTEx_ReceiveToIdle_DMA(&huart1, uart1_rx_dma_buffer, sizeof(uart1_rx_dma_buffer));

    // 初始化UART2环形缓冲区（ESP32通信）
    rt_ringbuffer_init(&uart2_ringbuffer, ringbuffer2_pool, sizeof(ringbuffer2_pool));
    HAL_UARTEx_ReceiveToIdle_DMA(&huart2, uart2_rx_dma_buffer, sizeof(uart2_rx_dma_buffer));

    // 初始化UART6环形缓冲区（AS608指纹）
    rt_ringbuffer_init(&uart6_ringbuffer, ringbuffer6_pool, sizeof(ringbuffer6_pool));
    HAL_UARTEx_ReceiveToIdle_DMA(&huart6, uart6_rx_dma_buffer, sizeof(uart6_rx_dma_buffer));
    
    // 初始化UART3环形缓冲区（XH3650 NFC）
    rt_ringbuffer_init(&uart3_ringbuffer, ringbuffer3_pool, sizeof(ringbuffer3_pool));
    HAL_UARTEx_ReceiveToIdle_DMA(&huart3, uart3_rx_dma_buffer, sizeof(uart3_rx_dma_buffer));
}

/**
 * @brief (供驱动层调用) 发送指定长度的数据
 * @param data 要发送的数据缓冲区指针
 * @param size 要发送的数据长度
 * @retval None
 */
void uart_send_data(uint8_t* data, uint16_t size)
{
    HAL_UART_Transmit(&huart6, data, size, 0xFFFF);
}

/**
 * @brief (供驱动层调用) 从环形缓冲区中获取指定长度的数据
 * @param data 用于存放数据的缓冲区指针
 * @param size 期望读取的数据长度
 * @retval uint16_t 实际读取到的数据长度
 */
uint16_t uart_get_data(uint8_t* data, uint16_t size)
{
    return rt_ringbuffer_get(&uart6_ringbuffer, data, size);
}

/**
 * @brief 一次性初始化串口与 AS608（日志USART1，通信USART6）
 * @note 内部调用 uart_app_init() 与 AS60x_Init(&huart6)，并打印初始化完成日志
 */
/* ========== AS608 Flash管理配置 ========== */
/* 
 * 选项1: CLEAR_ONCE - 一次性清空（推荐）
 *   - 只清空一次，清空后改为 NEVER_CLEAR
 *   - 用于清理旧的损坏数据
 *   - 之后永久保存，不需要每次清空
 *
 * 选项2: ALWAYS_CLEAR - 每次上电清空（不推荐）
 *   - 每次开机都清空指纹库
 *   - 每次都要重新录入，体验很差
 *
 * 选项3: NEVER_CLEAR - 从不清空（默认）
 *   - 保留AS608 Flash中的指纹数据
 *   - 正常使用模式
 */
#define AS608_FLASH_MODE_NEVER_CLEAR   0  /* 从不清空 */
#define AS608_FLASH_MODE_CLEAR_ONCE    1  /* 一次性清空 */
#define AS608_FLASH_MODE_ALWAYS_CLEAR  2  /* 每次上电清空 */

/* ⚙️ 配置：选择清空模式 */
#define AS608_FLASH_MODE  AS608_FLASH_MODE_NEVER_CLEAR  /* 改为 CLEAR_ONCE 可一次性清空旧数据 */

void AS608_Init(void)
{
    AS60x_Init(&huart6);
    
    /* 等待AS608模块启动稳定（重要！避免重启后检测不到）*/
    HAL_Delay(500);  // 延时500ms
    
    /* Flash管理：根据配置决定是否清空指纹库 */
    #if (AS608_FLASH_MODE == AS608_FLASH_MODE_CLEAR_ONCE)
        my_printf(&huart1, "[AS608] ⚠️ CLEAR_ONCE mode: Clearing all fingerprints...\r\n");
        if (AS60x_EmptyDB() == AS60X_OK) {
            my_printf(&huart1, "[AS608] ✓ All fingerprints cleared!\r\n");
            my_printf(&huart1, "[AS608] ⚠️ Please change AS608_FLASH_MODE to NEVER_CLEAR to avoid clearing again\r\n");
        } else {
            my_printf(&huart1, "[AS608] ✗ Clear failed!\r\n");
        }
    #elif (AS608_FLASH_MODE == AS608_FLASH_MODE_ALWAYS_CLEAR)
        my_printf(&huart1, "[AS608] ⚠️ ALWAYS_CLEAR mode: Clearing all fingerprints on every boot...\r\n");
        if (AS60x_EmptyDB() == AS60X_OK) {
            my_printf(&huart1, "[AS608] ✓ All fingerprints cleared!\r\n");
        } else {
            my_printf(&huart1, "[AS608] ✗ Clear failed!\r\n");
        }
    #else
        my_printf(&huart1, "[AS608] Normal mode: Fingerprints will be preserved\r\n");
    #endif
    
    my_printf(&huart1, "[AS608] TestInit done\r\n");
}

/**
 * @brief 从UART3环形缓冲区读取数据（供XH3650驱动调用）
 */
uint16_t uart3_get_data(uint8_t* data, uint16_t size)
{
    return rt_ringbuffer_get(&uart3_ringbuffer, data, size);
}

/**
 * @brief 向UART3发送数据（供XH3650驱动调用）
 */
void uart3_send_data(uint8_t* data, uint16_t size)
{
    HAL_UART_Transmit(&huart3, data, size, 100);
}

/**
 * @brief 查询UART3环形缓冲区有多少字节数据
 */
uint16_t uart3_available(void)
{
    return rt_ringbuffer_data_len(&uart3_ringbuffer);
}

/**
 * @brief 从UART2环形缓冲区读取数据（供uart_protocol调用）
 */
uint16_t uart2_get_data(uint8_t* data, uint16_t size)
{
    return rt_ringbuffer_get(&uart2_ringbuffer, data, size);
}

/**
 * @brief 向UART2发送数据（供uart_protocol调用）
 */
void uart2_send_data(uint8_t* data, uint16_t size)
{
    HAL_UART_Transmit(&huart2, data, size, 100);
}

/**
 * @brief 查询UART2环形缓冲区有多少字节数据
 */
uint16_t uart2_available(void)
{
    return rt_ringbuffer_data_len(&uart2_ringbuffer);
}

/**
 * @brief AS608 轮询测试（首次：读系统参数 + 采图）
 * @note 将通过串口1打印结果；抓包日志由 component/as608/as608.c 的 AS60X_DEBUG 提供
 */
void AS608_TestPoll(void)
{
	static uint8_t did_selftest = 0;   // 改成 static，避免每次都重新自检
  static uint8_t busy = 0;           // 防重入保护：避免上一次尚未返回又被调用
  

			AS60x_Status st = AS60x_GetImage();
		if (st == AS60X_NO_FINGER) {
					my_printf(&huart1, "[AS608] No finger, press and retry...\r\n");
			} else if (st == AS60X_OK) {
					my_printf(&huart1, "[AS608] Image captured\r\n");
			} else {
					my_printf(&huart1, "[AS608] GetImage err=%d\r\n", st);
			}

			did_selftest = 1;
			busy = 0;
    /* 如需：在此扩展录入/验证测试
     * 例如：
     *   // AS60x_EnrollFingerprint(1);
     *   // uint16_t id,score; AS60x_VerifyFingerprint(&id,&score);
     */
}
