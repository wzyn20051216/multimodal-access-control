/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "FreeRTOS.h"
#include "task.h"
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <string.h>            // 提供 strlen()
#include "oled_app.h"          // 提供 Oled_Task()
#include "ebtn.h"              // 提供 ebtn_process()
#include "fingerprint_app.h"   // 提供 FingerprintApp_Task()
#include "nfc_app.h"           // 提供 NfcApp_Task()
#include "fusion_engine.h"     // 提供 FusionEngine_*()
#include "uart_protocol.h"     // 提供 Protocol_*() - 与ESP32通信
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */

/* USER CODE END Variables */
/* Definitions for Task_UI */
osThreadId_t Task_UIHandle;
const osThreadAttr_t Task_UI_attributes = {
  .name = "Task_UI",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityRealtime,
};
/* Definitions for Task_Fingerprin */
osThreadId_t Task_FingerprinHandle;
const osThreadAttr_t Task_Fingerprin_attributes = {
  .name = "Task_Fingerprin",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* Definitions for Task_NFC */
osThreadId_t Task_NFCHandle;
const osThreadAttr_t Task_NFC_attributes = {
  .name = "Task_NFC",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityBelowNormal,
};
/* Definitions for Task_PIN */
osThreadId_t Task_PINHandle;
const osThreadAttr_t Task_PIN_attributes = {
  .name = "Task_PIN",
  .stack_size = 768 * 4,
  .priority = (osPriority_t) osPriorityAboveNormal,
};
/* Definitions for Task_Fusion */
osThreadId_t Task_FusionHandle;
const osThreadAttr_t Task_Fusion_attributes = {
  .name = "Task_Fusion",
  .stack_size = 512 * 4,
  .priority = (osPriority_t) osPriorityHigh,
};
/* Definitions for authResultQueue */
osMessageQueueId_t authResultQueueHandle;
const osMessageQueueAttr_t authResultQueue_attributes = {
  .name = "authResultQueue"
};
/* Definitions for oledMutex */
osMutexId_t oledMutexHandle;
const osMutexAttr_t oledMutex_attributes = {
  .name = "oledMutex"
};
/* Definitions for uart1Mutex */
osMutexId_t uart1MutexHandle;
const osMutexAttr_t uart1Mutex_attributes = {
  .name = "uart1Mutex"
};

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */

/* 远程命令回调函数（处理来自ESP32/上位机的命令） */
static void Protocol_CommandHandler(RemoteCommand_t cmd, const char* param);

/* USER CODE END FunctionPrototypes */

void Startask_UI(void *argument);
void StartTask02(void *argument);
void StartTask_NFC(void *argument);
void StartTask_PIN(void *argument);
void StartTask_Fusion(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/* Hook prototypes */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName);

/* USER CODE BEGIN 4 */
/**
 * @brief  栈溢出钩子函数
 * @param  xTask: 发生溢出的任务句柄
 * @param  pcTaskName: 任务名称
 */
void vApplicationStackOverflowHook(xTaskHandle xTask, signed char *pcTaskName)
{
   /* 防止编译警告 */
   (void)xTask;
   
   /* 打印错误信息（如果 UART 已初始化）*/
   // my_printf(&huart1, "[FATAL] Stack overflow in task: %s\r\n", pcTaskName);
   
   /* 停止系统，方便调试 */
   taskDISABLE_INTERRUPTS();
   while(1);
}

/**
 * @brief  内存分配失败钩子函数
 */
void vApplicationMallocFailedHook(void)
{
   /* 打印错误信息 */
   // my_printf(&huart1, "[FATAL] Heap memory exhausted!\r\n");
   
   /* 停止系统 */
   taskDISABLE_INTERRUPTS();
   while(1);
}
/* USER CODE END 4 */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */
  /* Create the mutex(es) */
  /* creation of oledMutex */
  oledMutexHandle = osMutexNew(&oledMutex_attributes);

  /* creation of uart1Mutex */
  uart1MutexHandle = osMutexNew(&uart1Mutex_attributes);

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of authResultQueue */
  authResultQueueHandle = osMessageQueueNew (5, sizeof(uint16_t), &authResultQueue_attributes);

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of Task_UI */
  Task_UIHandle = osThreadNew(Startask_UI, NULL, &Task_UI_attributes);

  /* creation of Task_Fingerprin */
  Task_FingerprinHandle = osThreadNew(StartTask02, NULL, &Task_Fingerprin_attributes);

  /* creation of Task_NFC */
  Task_NFCHandle = osThreadNew(StartTask_NFC, NULL, &Task_NFC_attributes);

  /* creation of Task_PIN */
  Task_PINHandle = osThreadNew(StartTask_PIN, NULL, &Task_PIN_attributes);

  /* creation of Task_Fusion */
  Task_FusionHandle = osThreadNew(StartTask_Fusion, NULL, &Task_Fusion_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  
  /* 调试：检查任务是否创建成功 */
  if (Task_UIHandle == NULL) {
      Error_Handler();  // Task_UI 创建失败，进入 Error_Handler
  }
  
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_Startask_UI */
/**
  * @brief  Function implementing the Task_UI thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_Startask_UI */
__weak void Startask_UI(void *argument)
{
  /* USER CODE BEGIN Startask_UI */
  
  /* 任务初始化 */
  (void)argument;
  
  /* 任务启动调试信息 */
  extern UART_HandleTypeDef huart1;
  const char *task_start = "[OLED] UI Task started!\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t*)task_start, strlen(task_start), 1000);
  
  /* Infinite loop */
  for(;;)
  {
    /* 获取 OLED 互斥锁 */
    if (osMutexAcquire(oledMutexHandle, 10) == osOK)
    {
      /* 调用原有的 OLED 刷新函数 */
      Oled_Task();
      
      /* 释放互斥锁 */
      osMutexRelease(oledMutexHandle);
    }
    
    /* 每 5ms 刷新一次（200Hz，与原来一致）*/
    osDelay(5);
  }
  /* USER CODE END Startask_UI */
}

/* USER CODE BEGIN Header_StartTask02 */
/**
* @brief Function implementing the Task_Fingerprin thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask02 */
__weak void StartTask02(void *argument)
{
  /* USER CODE BEGIN StartTask02 */
  
  /* 指纹任务初始化 */
  (void)argument;
  
  /* 任务启动调试信息 */
  extern UART_HandleTypeDef huart1;
  const char *task_start = "[FP] Fingerprint task started!\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t*)task_start, strlen(task_start), 1000);
  
  /* Infinite loop */
  for(;;)
  {
    /* 调用指纹应用后台任务（处理状态机）*/
    FingerprintApp_Task();
    
    /* 每 20ms 执行一次（适合指纹模块响应速度）*/
    osDelay(20);
  }
  /* USER CODE END StartTask02 */
}

/* USER CODE BEGIN Header_StartTask_NFC */
/**
* @brief Function implementing the Task_NFC thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_NFC */
__weak void StartTask_NFC(void *argument)
{
  /* USER CODE BEGIN StartTask_NFC */
  
  /* NFC 任务初始化 */
  (void)argument;
  
  /* 任务启动调试信息 */
  extern UART_HandleTypeDef huart1;
  const char *task_start = "[NFC] NFC task started!\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t*)task_start, strlen(task_start), 1000);
  
  /* Infinite loop */
  for(;;)
  {
    /* 调用 NFC 应用后台任务（处理状态机）*/
    NfcApp_Task();
    
    /* 每 50ms 执行一次（NFC 刷卡响应时间要求不高）*/
    osDelay(50);
  }
  /* USER CODE END StartTask_NFC */
}

/* USER CODE BEGIN Header_StartTask_PIN */
/**
* @brief Function implementing the Task_PIN thread.
* @param argument: Not used
* @retval None
*/
/* USER CODE END Header_StartTask_PIN */
__weak void StartTask_PIN(void *argument)
{
  /* USER CODE BEGIN StartTask_PIN */
  
  /* PIN 任务初始化 */
  (void)argument;
  
  /* 任务启动调试信息 */
  extern UART_HandleTypeDef huart1;
  const char *task_start = "[KEY] Key scan task started!\r\n";
  HAL_UART_Transmit(&huart1, (uint8_t*)task_start, strlen(task_start), 1000);
  
  /* Infinite loop */
  for(;;)
  {
    /* 按键扫描（每 10ms 调用一次）*/
    ebtn_process(HAL_GetTick());
    
    /* TODO: 未来可以在这里添加 PIN 码输入逻辑 */
    // PinUnlock_Task();
    
    /* 每 10ms 执行一次（与裸机时的 TIM6 中断频率一致）*/
    osDelay(10);
  }
  /* USER CODE END StartTask_PIN */
}

/* USER CODE BEGIN Header_StartTask_Fusion */
/**
* @brief Function implementing the Task_Fusion thread.
* @param argument: Not used
* @retval None
* @note 融合决策引擎任务 - 实时融合多模态认证结果
*/
/* USER CODE END Header_StartTask_Fusion */
__weak void StartTask_Fusion(void *argument)
{
  /* USER CODE BEGIN StartTask_Fusion */
  
  (void)argument;
  
  /* 等待其他模块初始化完成 */
  osDelay(500);
  
  /* 初始化通信协议（注册远程命令回调函数） */
  Protocol_Init(Protocol_CommandHandler);
  
  uint32_t decision_time = 0;  /* 记录决策做出的时间 */
  uint8_t waiting_reset = 0;   /* 标记是否在等待重置 */
  FusionDecision_t last_decision = DECISION_NONE;  /* 上次决策 */
  
  for(;;)
  {
    /* 处理协议任务（心跳、命令接收） */
    Protocol_Task();
    
    /* ==================== 测试代码：已禁用（避免淹没ESP32） ==================== */
    // 如需测试，请手动调用 Protocol_SendAuthEvent()
    /* ==================== 测试代码结束 ==================== */
    
    /* 执行融合决策（只在没有待处理决策时） */
    FusionDecision_t decision = FusionEngine_MakeDecision();
    
    /* 检查是否有新决策 */
    if (FusionEngine_HasNewDecision())
    {
      if (decision == DECISION_GRANT || decision == DECISION_DENY)
      {
        /* 获取融合分数 */
        float score = FusionEngine_GetScore();
        
        /* 发送融合决策到ESP32/上位机 */
        Protocol_SendDecision(decision, score);
        
        /* 记录决策时间，延迟3秒后再重置（让用户看到结果） */
        decision_time = HAL_GetTick();
        waiting_reset = 1;
        last_decision = decision;
        
        if (decision == DECISION_GRANT)
        {
          /* 授权通过 - 可以在这里控制门锁GPIO */
          // 示例：HAL_GPIO_WritePin(LOCK_GPIO_Port, LOCK_Pin, GPIO_PIN_SET);
        }
      }
    }
    
    /* 检查是否需要重置融合引擎 */
    if (waiting_reset && (HAL_GetTick() - decision_time >= 3000))
    {
      /* 3秒后重置融合引擎，准备下一次认证 */
      FusionEngine_Reset();
      waiting_reset = 0;
      last_decision = DECISION_NONE;
      
      /* 可以在这里关闭门锁GPIO */
      // HAL_GPIO_WritePin(LOCK_GPIO_Port, LOCK_Pin, GPIO_PIN_RESET);
    }
    
    /* 每 500ms 执行一次决策（降低频率，减少调试输出） */
    osDelay(500);
  }
  /* USER CODE END StartTask_Fusion */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */

/**
 * @brief  远程命令处理回调函数
 * @param  cmd: 命令类型
 * @param  param: 命令参数（可能为NULL）
 * @note   在收到ESP32/上位机的命令时被调用
 */
static void Protocol_CommandHandler(RemoteCommand_t cmd, const char* param)
{
    extern UART_HandleTypeDef huart1;
    
    switch (cmd) {
        case CMD_UNLOCK:
            /* 远程开门命令 */
            my_printf(&huart1, "[REMOTE] Execute: UNLOCK\r\n");
            // TODO: 控制门锁GPIO
            // HAL_GPIO_WritePin(LOCK_GPIO_Port, LOCK_Pin, GPIO_PIN_SET);
            // osDelay(3000);  // 保持3秒
            // HAL_GPIO_WritePin(LOCK_GPIO_Port, LOCK_Pin, GPIO_PIN_RESET);
            break;
            
        case CMD_LOCK:
            /* 紧急锁定命令 */
            my_printf(&huart1, "[REMOTE] Execute: EMERGENCY LOCK\r\n");
            // TODO: 锁定所有功能
            break;
            
        case CMD_RESET_FUSION:
            /* 重置融合引擎 */
            my_printf(&huart1, "[REMOTE] Execute: RESET FUSION\r\n");
            FusionEngine_Reset();
            break;
            
        case CMD_SYNC_TIME:
            /* 同步RTC时间 */
            my_printf(&huart1, "[REMOTE] Execute: SYNC TIME = %s\r\n", param ? param : "NULL");
            // TODO: 解析时间戳并设置RTC
            break;
            
        case CMD_SET_PARAM:
            /* 设置系统参数 */
            my_printf(&huart1, "[REMOTE] Execute: SET PARAM = %s\r\n", param ? param : "NULL");
            // TODO: 解析参数并设置（如融合权重、阈值等）
            break;
            
        default:
            my_printf(&huart1, "[REMOTE] Unknown command: %d\r\n", cmd);
            break;
    }
}

/* USER CODE END Application */

