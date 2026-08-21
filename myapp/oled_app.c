#include "oled_app.h"
#include "u8g2.h"
#include "stm32f4xx_hal.h"
#include "gpio.h"
#include "i2c.h"
#include <stdint.h>
#include <stdio.h>
#include "rtc.h"

#include "my_anim_anim.h"
#include "key_app.h"
#include "menu_app.h"
#include "pin_unlock.h"
#include "nfc_app.h"
#include "factory_reset.h"
#include "fusion_engine.h"  /* 融合决策引擎 */



u8g2_t u8g2;

extern RTC_HandleTypeDef hrtc;





/* u8g2 的 GPIO 和延时回调（适配 STM32 HAL） */
uint8_t u8g2_gpio_and_delay_stm32(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
  switch (msg)
  {
    case U8X8_MSG_GPIO_AND_DELAY_INIT:
      // 使用硬件 I2C，无需额外 GPIO 初始化；复位脚在 RESET 消息里控制
      break;

    case U8X8_MSG_DELAY_MILLI:
      HAL_Delay(arg_int);
      break;

    case U8X8_MSG_DELAY_10MICRO:
      // 简易忙等待，计数因子可按 CPU 频率微调（去除 __NOP 依赖）
      for (volatile uint32_t i = 0; i < 200U; ++i) {;}
      break;

    case U8X8_MSG_DELAY_100NANO:
      // 极短延时占位（去除 __NOP 依赖）
      for (volatile uint32_t i = 0; i < 5U; ++i) {;}
      break;

    case U8X8_MSG_GPIO_I2C_CLOCK:
    case U8X8_MSG_GPIO_I2C_DATA:
      // 仅软件 I2C 需要，硬件 I2C 可忽略
      break;

    case U8X8_MSG_GPIO_CS:
    case U8X8_MSG_GPIO_DC:
      // 仅 SPI 使用
      break;

    case U8X8_MSG_GPIO_RESET:
      // 复位引脚（PB2），由CubeMX配置
      // 这里可以留空，让MX_GPIO_Init处理
      break;

    case U8X8_MSG_GPIO_MENU_SELECT:
      u8x8_SetGPIOResult(u8x8, 0);
      break;

    default:
      u8x8_SetGPIOResult(u8x8, 1);
      break;
  }
  return 1;
}

/* u8g2 的硬件 I2C字节传输回调（使用 hi2c2） */
uint8_t u8x8_byte_hw_i2c(u8x8_t *u8x8, uint8_t msg, uint8_t arg_int, void *arg_ptr)
{
  static uint8_t buffer[32];
  static uint8_t buf_idx = 0;
  uint8_t *data;

  switch (msg)
  {
    case U8X8_MSG_BYTE_SEND:
      data = (uint8_t*)arg_ptr;
      while (arg_int > 0)
      {
        buffer[buf_idx++] = *data++;
        arg_int--;
      }
      break;

    case U8X8_MSG_BYTE_INIT:
      // I2C 已在 MX_I2C2_Init() 初始化
      break;

    case U8X8_MSG_BYTE_SET_DC:
      // I2C 不需要 DC
      break;

    case U8X8_MSG_BYTE_START_TRANSFER:
      buf_idx = 0;
      break;

    case U8X8_MSG_BYTE_END_TRANSFER:
      if (HAL_I2C_Master_Transmit(&hi2c2, u8x8_GetI2CAddress(u8x8), buffer, buf_idx, 100) != HAL_OK)
        return 0;
      break;

    default:
      return 0;
  }
  return 1;
}

/* u8g2 初始化，替代原 OLED_Init */
void Oled_Init(void)
{
  // 先做一次硬件复位（PB2）：低>=3ms -> 高>=100ms
//  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_RESET);
//  HAL_Delay(5);
//  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_2, GPIO_PIN_SET);
//  HAL_Delay(100);

  // 可选：快速探测设备就绪（如需调试）
  // if (HAL_I2C_IsDeviceReady(&hi2c2, OLED_ADDR, 3, 10) != HAL_OK) {
  //   // 根据需要切到 0x7A 或降低速率到 100kHz 重新初始化 I2C
  // }

  // 选择与你屏幕匹配的 setup：SSD1306 + I2C + 128x64 + 全缓冲
	
  u8g2_Setup_ssd1306_i2c_128x64_noname_f(&u8g2, U8G2_R0, u8x8_byte_hw_i2c, u8g2_gpio_and_delay_stm32);

  // 设置 I2C 8位地址（与现有驱动保持一致：0x78 或 0x7A）
  u8x8_SetI2CAddress(&u8g2.u8x8, OLED_ADDR);

  // 初始化并点亮屏幕
  u8g2_InitDisplay(&u8g2);
  u8g2_SetPowerSave(&u8g2, 0);
	
}


/*主界面 即上电所显示界面*/
void oled_main()
{
	/* 使用 RTC 获取当前时间与日期 */
  RTC_TimeTypeDef sTime;
  RTC_DateTypeDef sDate;
  HAL_RTC_GetTime(&hrtc, &sTime, RTC_FORMAT_BIN);
  HAL_RTC_GetDate(&hrtc, &sDate, RTC_FORMAT_BIN); /* 必须紧跟在 GetTime 之后 */

  /* 格式化：大时间 HH:MM */
  char time_big[6];
  time_big[0] = '0' + (sTime.Hours / 10);
  time_big[1] = '0' + (sTime.Hours % 10);
  time_big[2] = ':';
  time_big[3] = '0' + (sTime.Minutes / 10);
  time_big[4] = '0' + (sTime.Minutes % 10);
  time_big[5] = '\0';

  /* 格式化：日期 YYYY.MM.DD */
  char date_str[11];
  uint16_t year = 2000 + sDate.Year; /* BIN 模式下 Year 为 0-99 */
  date_str[0] = '0' + (year / 1000);
  date_str[1] = '0' + ((year / 100) % 10);
  date_str[2] = '0' + ((year / 10) % 10);
  date_str[3] = '0' + (year % 10);
  date_str[4] = '.';
  date_str[5] = '0' + (sDate.Month / 10);
  date_str[6] = '0' + (sDate.Month % 10);
  date_str[7] = '.';
  date_str[8] = '0' + (sDate.Date / 10);
  date_str[9] = '0' + (sDate.Date % 10);
  date_str[10] = '\0';

  /* 格式化：底部右侧 秒 "SS" */
  char sec_str[3];
  sec_str[0] = '0' + (sTime.Seconds / 10);
  sec_str[1] = '0' + (sTime.Seconds % 10);
  sec_str[2] = '\0';

  

  /* 绘制界面 */
  u8g2_SetDrawColor(&u8g2, 1);
  u8g2_ClearBuffer(&u8g2);



  /* 顶部左侧信号（RSSI）动态条（保留左上角） */
  {
    uint8_t rssi_level = (sTime.Seconds % 5); // 0-4，可改为真实 RSSI 映射
    const uint8_t x0[4] = {0, 4, 8, 12};
    const uint8_t y0[4] = {9, 6, 3, 0};
    const uint8_t h[4]  = {3, 6, 9, 12};
    for (uint8_t i = 0; i < 4; ++i) {
      if (i < rssi_level) {
        u8g2_DrawBox(&u8g2, x0[i], y0[i], 3, h[i]);
      } else {
        u8g2_DrawFrame(&u8g2, x0[i], y0[i], 3, h[i]); // 空条框
      }
    }
  }

  /* 顶部右侧 Wi‑Fi 图标（与电池并排） */
  // 在电池左侧画 3 段弧线 + 中心点，位置位于状态栏高度 0~12 像素范围
  // 选择中心点靠右：cx=104, cy=6；弧半径 2/4/6，绘制下半圆弧近似 Wi‑Fi 图案
  // Wi‑Fi 弧线改为向上张开（20°~160°），中心点稍下移
//u8g2_DrawCircle(&u8g2, 102, 8, 6, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
//u8g2_DrawCircle(&u8g2, 102, 8, 4, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
//u8g2_DrawCircle(&u8g2, 102, 8, 2, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
///*中心点也随之左移 4px（105→101） */
//u8g2_DrawBox(&u8g2, 101, 10, 2, 2);

u8g2_DrawArc(&u8g2, 102, 8, 6, 0, 125); // 外弧（更短）
u8g2_DrawArc(&u8g2, 102, 9, 4, 15, 110); // 中弧
u8g2_DrawArc(&u8g2, 102, 10, 2, 20, 105); // 内弧
u8g2_DrawBox(&u8g2, 101, 10, 2, 2);      // 中心点（保持和前面一致）

/* 框大小可按字体微调 */
    




  /* 顶部右侧电池图标（半充电） */
  // 主体外框 14x8，位置靠右；端子 2x4
  u8g2_DrawFrame(&u8g2, 112, 2, 14, 8);  // 电池主体外框
  u8g2_DrawBox(&u8g2, 126, 4, 2, 4);     // 正极端子
  // 半充填充（留内边距 1px），填充宽度约一半
  u8g2_DrawBox(&u8g2, 114, 4, 5, 4);     // 50% 电量示例

  /* 右侧电池下方播放动画（my_anim_anim） */
  {

    static uint32_t s_last_ms = 0;
    static uint16_t s_frame = 0;
    uint32_t now = HAL_GetTick();
    uint32_t fps = (MY_ANIM_TARGET_FPS > 0 ? MY_ANIM_TARGET_FPS : 10);
    uint32_t period = 1000u / fps;
    if (now - s_last_ms >= period) {
      s_last_ms = now;
      s_frame++;
      if (s_frame >= MY_ANIM_FRAME_COUNT) s_frame = 0;
    }
    uint8_t x = (MY_ANIM_W <= 128) ? (128 - MY_ANIM_W) : 0;
    uint8_t y = 16; /* 状态栏下方 */
    u8g2_DrawXBM(&u8g2, x, y, MY_ANIM_W, MY_ANIM_H, MY_ANIM_bits[s_frame]);
  }


  /* 中部大时间 */
  u8g2_SetFont(&u8g2, u8g2_font_logisoso32_tn);
  u8g2_DrawStr(&u8g2, 3, 48, time_big);

  /* 日期 */
  u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
  u8g2_DrawStr(&u8g2, 40, 60, date_str);
  
  /* 底部左侧"菜单" */
  u8g2_SetFont(&u8g2, u8g2_font_wqy12_t_gb2312);
  u8g2_SetDrawColor(&u8g2, 1);
  u8g2_DrawBox(&u8g2, 0, 48, 25, 20);
  u8g2_SetDrawColor(&u8g2, 0);
  u8g2_DrawUTF8(&u8g2, 0, 62, "\xE8\x8F\x9C\xE5\x8D\x95");  /* "菜单" */
  
  /* 底部右侧显示秒 */
  u8g2_SetDrawColor(&u8g2, 1);
  u8g2_SetFont(&u8g2, u8g2_font_6x10_tf);
  u8g2_DrawStr(&u8g2, 110, 62, sec_str);

  u8g2_SendBuffer(&u8g2);
}















/* u8g2 显示任务示例，替代原 Oled_Task */
void Oled_Task(void)
{
	static uint8_t was_pin_active = 0;   /* 记录上一次PIN界面是否活动 */
	static uint8_t was_fp_active = 0;    /* 记录上一次指纹界面是否活动 */
	uint8_t is_pin_active;
	uint8_t is_fp_active;
	
	/* 检查PIN验证结果（用于指纹录入/查看） */
	FingerprintApp_CheckPINResult();
	
	/* 检查NFC PIN验证结果（用于NFC录入） */
	Menu_CheckNFCPINResult();
	
	/* 处理恢复出厂设置状态机 */
	FactoryReset_Task();
	
	/* 重新检查所有模块状态（CheckResult可能启动了新模块） */
	is_pin_active = PinUnlock_IsActive();
	is_fp_active = FingerprintApp_IsActive();
	uint8_t is_nfc_active = NfcApp_IsActive();
	uint8_t is_factory_reset_active = (FactoryReset_GetState() != RESET_STATE_IDLE);
	
	/* 检测PIN界面从活动变为非活动（自动退出） */
	if (was_pin_active && !is_pin_active)
	{
		/* 根据成功/失败决定返回位置 */
		if (PinUnlock_WasSuccess()) {
			/* 成功：返回主界面 */
			g_ui_in_menu = 0;
		} else {
			/* 失败或取消：返回二级菜单 */
			g_ui_in_menu = 1;
		}
	}
	was_pin_active = is_pin_active;  /* 保存当前状态，用于下次检测 */
	
	/* 检测指纹界面从活动变为非活动（自动退出） */
	if (was_fp_active && !is_fp_active)
	{
		/* 指纹操作完成后，始终返回二级菜单（指纹解锁菜单） */
		g_ui_in_menu = 1;
	}
	was_fp_active = is_fp_active;  /* 保存当前状态，用于下次检测 */
	
	/* 恢复出厂设置界面优先级最高（显示在PIN验证之前，因为恢复出厂会调用PIN） */
	if (is_factory_reset_active && FactoryReset_GetState() != RESET_STATE_PIN_VERIFY)
	{
		FactoryReset_Draw(&u8g2);
		return;
	}
	
	/* PIN解锁界面优先级第二（恢复出厂的PIN验证也在这里显示） */
	if (is_pin_active) 
	{
		PinUnlock_Draw(&u8g2);
		return;
	}
	
	/* 指纹应用界面优先级第三 */
	if (is_fp_active) 
	{
		FingerprintApp_Draw(&u8g2);
		return;
	}
	
	/* NFC应用界面优先级第四 */
	if (is_nfc_active)
	{
		NfcApp_Draw(&u8g2);
		return;
	}
	
	/* 全屏菜单模式：进入菜单后仅绘制菜单内容，不绘制主界面 */
	if (g_ui_in_menu) 
	{
		/* 更新菜单动画（一级菜单滑动效果）*/
		menu_update_animation();
		
		/* 菜单模式：由 menu_app 绘制单图标轮播（支持动画）*/
		menu_draw_current(&u8g2);
		return;
	}
	
	/*主界面（上电后的画面）*/
	oled_main();


	
}
