#include "scheduler.h"
#include "fingerprint_app.h"
#include "nfc_app.h"



// 全局变量，用于存储任务数量
uint8_t task_num;

typedef struct {
    void (*task_func)(void);
    uint32_t rate_ms;
    uint32_t last_run;
} task_t;



// 静态任务数组，每个任务包含：任务函数、执行周期（毫秒）、上次运行时间（毫秒）
static task_t scheduler_task[] =
{
    //{xunji_error_think,1,0}, // 每1ms执行一次xunji_error_think任务,大于500ms是说明出圈
   //{key_process_simple,10,0},
	 {Oled_Task,5,0},
	 {FingerprintApp_Task,50,0}, // 指纹应用后台任务，每50ms执行一次
	 {NfcApp_Task,50,0}, // NFC应用后台任务，每50ms执行一次
 //{AS608_TestPoll,200,0},
   //{xunji_proc, 10, 0}, // 每100ms执行一次xunji_proc任务

};

/**
 * @brief 调度器初始化函数
 * 计算任务数组元素个数，并将结果存储在 task_num 中
 */
void scheduler_init(void)
{
    // 计算任务数组元素个数，并将结果存储在 task_num 中
    task_num = sizeof(scheduler_task) / sizeof(task_t);
}

/**
 * @brief 调度器运行函数
 * 遍历任务数组，检查是否有任务需要执行。如果当前时间已经达到任务的执行周期，则执行该任务并更新上次运行时间
 */
void scheduler_run(void)
{
    // 遍历任务数组中的所有任务
    for (uint8_t i = 0; i < task_num; i++)
    {
        // 获取当前的系统时间（毫秒）
        uint32_t now_time = HAL_GetTick();

        // 检查当前时间是否达到任务的执行时间
        if (now_time >= scheduler_task[i].rate_ms + scheduler_task[i].last_run)
        {
            // 更新任务的上次运行时间为当前时间
            scheduler_task[i].last_run = now_time;

            // 执行任务函数
            scheduler_task[i].task_func();
        }
    }
}





