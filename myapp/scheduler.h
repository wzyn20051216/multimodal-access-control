#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "mydefine.h"
#include "tim.h"
void scheduler_init(void);
void scheduler_run(void);
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim);
void HAL_SYSTICK_Callback(void);
#endif
