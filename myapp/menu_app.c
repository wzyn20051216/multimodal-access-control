#include "menu_app.h"
#include "my_logo.h"
#include <string.h>
#include <stdio.h>
#include "zhiwen.h"
#include "nfc.h"
#include "pin.h"
#include "chuchang.h"
#include "pin_unlock.h"
#include "fingerprint_app.h"
#include "nfc_app.h"
#include "key_app.h"
#include "factory_reset.h"
#include "usart_app.h"
#include "usart.h"

typedef struct {
  const char* label_utf8;
  const uint8_t* bits;
  uint16_t w, h;
} MenuEntry;

/* UTF-8 标签 */
static const char LABEL_FP[]   = "\xE6\x8C\x87\xE7\xBA\xB9\xE8\xA7\xA3\xE9\x94\x81";          /* 指纹解锁 */
static const char LABEL_NFC[]  = "NFC\xE8\xA7\xA3\xE9\x94\x81";                                 /* NFC解锁 */
static const char LABEL_PIN[]  = "PIN\xE8\xA7\xA3\xE9\x94\x81";                                 /* PIN解锁 */
static const char LABEL_RST[]  = "\xE6\x81\xA2\xE5\xA4\x8D\xE5\x87\xBA\xE5\x8E\x82\xE8\xAE\xBE\xE7\xBD\xAE"; /* 恢复出厂设置 */
static const char TITLE_L1[]   = "\xE4\xB8\xBB\xE8\x8F\x9C\xE5\x8D\x95"; /* 主菜单 */
/* 一级菜单条目：*/
static MenuEntry s_entries[] = {
  { LABEL_FP,  zhiwen_bits, zhiwen_W, zhiwen_H },
  { LABEL_NFC, NFC_bits, NFC_W, NFC_H },
  { LABEL_PIN, PIN_bits, PIN_W, PIN_H },
  { LABEL_RST, chuchang_bits, chuchang_W, chuchang_H },
};
static const uint8_t s_count = (uint8_t)(sizeof(s_entries)/sizeof(s_entries[0]));
static uint8_t s_focus = 0;

/* 菜单深度：L1=一级轮播，L2=二级列表 */
typedef enum { MENU_DEPTH_L1 = 0, MENU_DEPTH_L2 = 1 } MenuDepth;
static uint8_t s_depth = MENU_DEPTH_L1;

/* === 动画系统 === */
typedef struct {
    uint8_t is_animating;      // 是否正在播放动画
    uint8_t from_idx;          // 起始索引
    uint8_t to_idx;            // 目标索引
    int16_t direction;         // 方向：-1=向左，+1=向右
    float   progress;          // 进度：0.0 ~ 1.0
    float   step;              // 每帧增量（根据帧率计算）
} MenuAnimation;

static MenuAnimation s_anim = {0, 0, 0, 0, 0.0f, 0.0f};

/* 动画参数 */
#define ANIM_DURATION_MS  250.0f   /* 动画总时长（毫秒）*/
#define ANIM_FPS          200.0f   /* 假设帧率（UI任务调用频率：5ms = 200 FPS）*/
#define ANIM_STEP         (1.0f / ((ANIM_DURATION_MS / 1000.0f) * ANIM_FPS))  /* 每帧进度增量 ≈ 0.0167 */

/* 轮播视图参数 */
#define CENTER_SCALE      1.0f     /* 中心图标缩放比例（正常大小）*/
#define SIDE_SCALE        0.6f     /* 侧边图标缩放比例（60%大小）*/
#define CENTER_X          64       /* 中心图标X位置（屏幕中心）*/
#define SIDE_OFFSET       40       /* 侧边图标偏移距离 */
#define FRAME_PADDING     4        /* 边框内边距 */

/* 缓动函数：EaseOutCubic（快速开始，慢速结束）*/
static float ease_out_cubic(float t) {
    float f = t - 1.0f;
    return f * f * f + 1.0f;
}

/* 缓动函数：EaseOutBack（回弹效果，iOS风格）*/
static float ease_out_back(float t) {
    float c1 = 1.70158f;
    float c3 = c1 + 1.0f;
    float f = t - 1.0f;
    return 1.0f + c3 * f * f * f + c1 * f * f;
}

/* 获取循环索引（支持负数和超出范围）*/
static uint8_t get_cyclic_index(int16_t idx) {
    while (idx < 0) idx += s_count;
    return (uint8_t)(idx % s_count);
}

/* 绘制带四角装饰的图标（中心高亮效果）*/
static void draw_icon_with_frame(u8g2_t* u8, int16_t x, int16_t y, const MenuEntry* entry) {
    /* 计算边框位置 */
    int16_t frame_x = x - FRAME_PADDING;
    int16_t frame_y = y - FRAME_PADDING;
    uint16_t frame_w = entry->w + FRAME_PADDING * 2;
    uint16_t frame_h = entry->h + FRAME_PADDING * 2;
    
    /* 绘制四个角的装饰线（L形） */
    uint8_t corner_len = 8;  /* 角标线长度 */
    
    /* 左上角 */
    u8g2_DrawHLine(u8, frame_x, frame_y, corner_len);              /* 水平线 */
    u8g2_DrawVLine(u8, frame_x, frame_y, corner_len);              /* 垂直线 */
    u8g2_DrawHLine(u8, frame_x, frame_y + 1, corner_len);          /* 双线加粗 */
    u8g2_DrawVLine(u8, frame_x + 1, frame_y, corner_len);          /* 双线加粗 */
    
    /* 右上角 */
    u8g2_DrawHLine(u8, frame_x + frame_w - corner_len, frame_y, corner_len);
    u8g2_DrawVLine(u8, frame_x + frame_w - 1, frame_y, corner_len);
    u8g2_DrawHLine(u8, frame_x + frame_w - corner_len, frame_y + 1, corner_len);
    u8g2_DrawVLine(u8, frame_x + frame_w - 2, frame_y, corner_len);
    
    /* 左下角 */
    u8g2_DrawHLine(u8, frame_x, frame_y + frame_h - 1, corner_len);
    u8g2_DrawVLine(u8, frame_x, frame_y + frame_h - corner_len, corner_len);
    u8g2_DrawHLine(u8, frame_x, frame_y + frame_h - 2, corner_len);
    u8g2_DrawVLine(u8, frame_x + 1, frame_y + frame_h - corner_len, corner_len);
    
    /* 右下角 */
    u8g2_DrawHLine(u8, frame_x + frame_w - corner_len, frame_y + frame_h - 1, corner_len);
    u8g2_DrawVLine(u8, frame_x + frame_w - 1, frame_y + frame_h - corner_len, corner_len);
    u8g2_DrawHLine(u8, frame_x + frame_w - corner_len, frame_y + frame_h - 2, corner_len);
    u8g2_DrawVLine(u8, frame_x + frame_w - 2, frame_y + frame_h - corner_len, corner_len);
    
    /* 绘制图标 */
    u8g2_DrawXBM(u8, x, y, entry->w, entry->h, entry->bits);
}

/* 绘制侧边图标（部分显示，营造等候感 + 半透明效果）*/
static void draw_side_icon(u8g2_t* u8, int16_t x, int16_t y, const MenuEntry* entry, uint8_t is_left) {
    /* 侧边图标使用裁剪显示，只露出部分 */
    /* 由于u8g2不直接支持裁剪，我们通过设置裁剪窗口实现 */
    if (is_left) {
        /* 左侧图标：只显示右半部分 */
        if (x + (int16_t)entry->w < 0) return;  /* 完全不可见 */
    } else {
        /* 右侧图标：只显示左半部分 */
        if (x > 128) return;  /* 完全不可见 */
    }
    
    /* 先绘制图标 */
    u8g2_DrawXBM(u8, x, y, entry->w, entry->h, entry->bits);
    
    /* 用棋盘格遮罩模拟50%透明度（iOS风格淡化）*/
    for (uint8_t py = 0; py < entry->h; py += 2) {
        for (uint8_t px = (py % 4 == 0 ? 0 : 1); px < entry->w; px += 2) {
            u8g2_SetDrawColor(u8, 0);  /* 擦除像素 */
            u8g2_DrawPixel(u8, x + px, y + py);
        }
    }
    u8g2_SetDrawColor(u8, 1);  /* 恢复 */
}

/* 二级列表当前焦点与每个一级项的子项数量 */
static uint8_t s_list_focus = 0;
static const uint8_t s_child_counts[] = { 
    4,  // 指纹解锁：指纹解锁、录入指纹、查看指纹、删除指纹
    3,  // NFC解锁：NFC验证、录入NFC卡、查看NFC卡
    2,  // PIN解锁：输入密码、修改密码
    1   // 恢复出厂设置：确认
};

/* NFC PIN验证状态 */
static uint8_t s_nfc_waiting_pin = 0;  /* 等待PIN验证以启动NFC录入 */
/*菜单初始化*/
void menu_init(void) {
  s_focus = 0;
  s_depth = MENU_DEPTH_L1;
  s_list_focus = 0;
  s_anim.is_animating = 0;
  s_anim.progress = 0.0f;
}

uint8_t menu_get_focus(void) { return s_focus; }
uint8_t menu_get_count(void) { return s_count; }
uint8_t menu_is_at_root(void) { return s_depth == MENU_DEPTH_L1; }

/**
 * @brief 检查NFC PIN验证结果
 */
void Menu_CheckNFCPINResult(void)
{
    /* 如果正在等待PIN验证，且PIN界面已关闭 */
    if (s_nfc_waiting_pin && !PinUnlock_IsActive())
    {
        s_nfc_waiting_pin = 0;
        
        /* 如果PIN验证成功，启动NFC录入 */
        if (PinUnlock_WasSuccess()) {
            my_printf(&huart1, "[MENU] PIN验证成功，启动NFC录入\r\n");
            NfcApp_StartEnroll();
        } else {
            my_printf(&huart1, "[MENU] PIN验证失败或取消，返回菜单\r\n");
            /* PIN验证失败或取消，返回二级菜单 */
            extern uint8_t g_ui_in_menu;
            g_ui_in_menu = 1;
        }
    }
}

/* 更新动画状态（每帧调用）*/
uint8_t menu_update_animation(void) {
  if (!s_anim.is_animating) return 0;
  
  /* 增加进度 */
  s_anim.progress += ANIM_STEP;
  
  /* 动画结束 */
  if (s_anim.progress >= 1.0f) {
    s_anim.progress = 1.0f;
    s_anim.is_animating = 0;
    /* 注意：s_focus 已在 focus_next/prev 中更新，这里不需要再更新 */
    return 0;  /* 动画结束 */
  }
  
  return 1;  /* 动画继续 */
}

/*循环滚动的功能：从第一个项目再往前就是最后一个项目，触发动画*/
static void focus_prev(void) {
  uint8_t new_focus;
  
  /* 如果正在播放动画，基于目标索引计算下一个位置（支持连续按键）*/
  uint8_t base_idx = s_anim.is_animating ? s_anim.to_idx : s_focus;
  
  if (base_idx == 0) new_focus = s_count - 1;
  else new_focus = base_idx - 1;
  
  /* 启动动画 */
  s_anim.is_animating = 1;
  s_anim.from_idx = base_idx;  /* 从当前目标位置开始 */
  s_anim.to_idx = new_focus;
  s_anim.direction = -1;  /* 向左 */
  s_anim.progress = 0.0f;
  
  /* 立即更新焦点，避免竞态条件 */
  s_focus = new_focus;
}

static void focus_next(void) {
  /* 如果正在播放动画，基于目标索引计算下一个位置（支持连续按键）*/
  uint8_t base_idx = s_anim.is_animating ? s_anim.to_idx : s_focus;
  uint8_t new_focus = (base_idx + 1) % s_count;
  
  /* 启动动画 */
  s_anim.is_animating = 1;
  s_anim.from_idx = base_idx;  /* 从当前目标位置开始 */
  s_anim.to_idx = new_focus;
  s_anim.direction = 1;  /* 向右 */
  s_anim.progress = 0.0f;
  
  /* 立即更新焦点，避免竞态条件 */
  s_focus = new_focus;
}

/* 根据深度解释方向键：L1 左右，L2 上下；OK 进入/动作，BACK 返回一级（退出菜单由外部处理 g_ui_in_menu=0） */
uint8_t menu_handle_click(uint16_t key_id) 
{
	/*在L1界面*/
  if (s_depth == MENU_DEPTH_L1) 
		{
    switch (key_id) {
      case KEY_ID_LEFT:  focus_prev(); return 1;
      case KEY_ID_RIGHT: focus_next(); return 1;
      case KEY_ID_UP:    focus_prev(); return 1; /* 兼容：UP当作上一项 */
      case KEY_ID_DOWN:  focus_next(); return 1; /* 兼容：DOWN当作下一项 */
      case KEY_ID_OK:
        s_depth = MENU_DEPTH_L2;
        s_list_focus = 0;
        return 1;
      case KEY_ID_BACK:
				
        return 1; /* 返回主屏由外部将 g_ui_in_menu=0 */
      default:
        return 0;
    }
  } 
	else /*L2*/
		{
    uint8_t cnt = (s_focus < (uint8_t)sizeof(s_child_counts)) ? s_child_counts[s_focus] : 0;
    if (cnt == 0) cnt = 1;
    switch (key_id) {
      case KEY_ID_UP:
        s_list_focus = (s_list_focus == 0) ? (cnt - 1) : (s_list_focus - 1);//光标移动
        return 1;
      case KEY_ID_DOWN:
        s_list_focus = (uint8_t)((s_list_focus + 1) % cnt);
        return 1;
      case KEY_ID_OK:
        /* 执行当前子项动作 */
        if (s_focus == 0) {  // 指纹解锁菜单（索引0）
            extern uint8_t g_ui_in_menu;
            if (s_list_focus == 0) {
                // 指纹解锁（验证模式，不需要PIN，但会检查锁定状态）
                FingerprintApp_Start(FP_MODE_VERIFY);
                g_ui_in_menu = 0;  // 退出菜单，进入指纹验证界面（即使锁定也会显示锁定界面）
            } else if (s_list_focus == 1) {
                // 录入指纹（需要PIN验证，锁定时PIN也会拦截）
                FingerprintApp_RequestWithPIN(FP_MODE_ENROLL);
                g_ui_in_menu = 0;  // 退出菜单，先进入PIN验证界面
            } else if (s_list_focus == 2) {
                // 查看指纹（需要PIN验证，锁定时PIN也会拦截）
                FingerprintApp_RequestWithPIN(FP_MODE_VIEW);
                g_ui_in_menu = 0;  // 退出菜单，先进入PIN验证界面
            } else if (s_list_focus == 3) {
                // 删除指纹（需要PIN验证，锁定时PIN也会拦截）
                FingerprintApp_RequestWithPIN(FP_MODE_DELETE);
                g_ui_in_menu = 0;  // 退出菜单，先进入PIN验证界面
            }
        } else if (s_focus == 2) {  // PIN解锁菜单（索引2）
            if (s_list_focus == 0) {
                // 输入密码（解锁模式）
                PinUnlock_Start(PIN_MODE_UNLOCK);
                extern uint8_t g_ui_in_menu;
                g_ui_in_menu = 0;  // 退出菜单，进入PIN界面（即使锁定也会显示锁定界面）
            } else if (s_list_focus == 1) {
                // 修改密码（修改模式）
                // 如果处于锁定状态，不允许修改密码
                if (!PinUnlock_IsLocked()) {
                    PinUnlock_Start(PIN_MODE_CHANGE);
                    extern uint8_t g_ui_in_menu;
                    g_ui_in_menu = 0;  // 退出菜单，进入PIN界面
                }
                // 如果锁定，则不做任何操作（保持在菜单）
            }
        }
        else if (s_focus == 1)  // NFC解锁
        {
            if (s_list_focus == 0) {
                // NFC验证（门禁解锁）
                NfcApp_StartVerify();
            } else if (s_list_focus == 1) {
                // 录入NFC卡（需要PIN验证）
                s_nfc_waiting_pin = 1;
                PinUnlock_SetSilentMode(1);  /* 静默模式，不显示成功提示 */
                PinUnlock_Start(PIN_MODE_UNLOCK);
                g_ui_in_menu = 0;  /* 退出菜单，先进入PIN验证界面 */
            } else if (s_list_focus == 2) {
                // 查看NFC卡
                NfcApp_StartViewList();
            }
        }
        else if (s_focus == 3)  // 恢复出厂设置
        {
            if (s_list_focus == 0) {
                // 启动恢复出厂设置流程
                FactoryReset_Start();
            }
        }
        return 1;
      case KEY_ID_BACK:
        s_depth = MENU_DEPTH_L1;
        return 1;
      default:
        /* 二级不响应左右（如需别名可加：LEFT=UP, RIGHT=DOWN） */
        return 0;
    }
  }
}

/* 绘制：L1 轮播视图（中心+侧边预览）；L2 显示简单列表占位信息 */
void menu_draw_current(u8g2_t* u8) {
  if (!u8) return;
  u8g2_ClearBuffer(u8);

  if (s_depth == MENU_DEPTH_L1) {
    /* 删除标题栏，更简洁，更像iOS主屏幕 */
    
    /* 图标基准Y坐标（往上移，利用释放的空间）*/
    int16_t icon_y = 10;
    
    /* === 动画模式：轮播滑动效果 === */
    if (s_anim.is_animating) {
      /* 应用缓动函数（iOS风格回弹效果）*/
      float eased_progress = ease_out_back(s_anim.progress);
      
      /* 计算水平偏移量 */
      int16_t offset = (int16_t)(eased_progress * 80.0f * (float)s_anim.direction);  /* 使用80而非128，因为侧边图标不在边缘 */
      
      /* 获取当前、左侧、右侧的图标索引 */
      uint8_t left_idx = get_cyclic_index(s_anim.from_idx - 1);
      uint8_t center_idx = s_anim.from_idx;
      uint8_t right_idx = get_cyclic_index(s_anim.from_idx + 1);
      uint8_t far_right_idx = get_cyclic_index(s_anim.from_idx + 2);  /* 如果向右滑动，需要显示更右侧的 */
      uint8_t far_left_idx = get_cyclic_index(s_anim.from_idx - 2);   /* 如果向左滑动，需要显示更左侧的 */
      
      const MenuEntry* left_entry = &s_entries[left_idx];
      const MenuEntry* center_entry = &s_entries[center_idx];
      const MenuEntry* right_entry = &s_entries[right_idx];
      
      /* 计算各图标的X位置（带动画偏移）*/
      int16_t center_x = CENTER_X - (int16_t)center_entry->w / 2 - offset;
      int16_t left_x = CENTER_X - (int16_t)left_entry->w / 2 - 80 - offset;    /* 左侧：中心-80 */
      int16_t right_x = CENTER_X - (int16_t)right_entry->w / 2 + 80 - offset;  /* 右侧：中心+80 */
      
      /* 根据方向绘制额外的图标 */
      if (s_anim.direction > 0) {  /* 向右滑动，需要显示更右侧的图标 */
        const MenuEntry* far_right_entry = &s_entries[far_right_idx];
        int16_t far_right_x = CENTER_X - (int16_t)far_right_entry->w / 2 + 160 - offset;
        draw_side_icon(u8, far_right_x, icon_y, far_right_entry, 0);
      } else {  /* 向左滑动，需要显示更左侧的图标 */
        const MenuEntry* far_left_entry = &s_entries[far_left_idx];
        int16_t far_left_x = CENTER_X - (int16_t)far_left_entry->w / 2 - 160 - offset;
        draw_side_icon(u8, far_left_x, icon_y, far_left_entry, 1);
      }
      
      /* 绘制左侧图标（小，无边框）*/
      draw_side_icon(u8, left_x, icon_y, left_entry, 1);
      
      /* 绘制右侧图标（小，无边框）*/
      draw_side_icon(u8, right_x, icon_y, right_entry, 0);
      
      /* 绘制中心图标（大，带边框）- 边框会随着移动逐渐消失 */
      if (eased_progress < 0.5f) {
        draw_icon_with_frame(u8, center_x, icon_y, center_entry);
      } else {
        /* 后半段：新的中心图标开始显示边框 */
        uint8_t new_center_idx = s_anim.to_idx;
        const MenuEntry* new_center_entry = &s_entries[new_center_idx];
        int16_t new_center_x = CENTER_X - (int16_t)new_center_entry->w / 2 - offset + (80 * s_anim.direction);
        draw_icon_with_frame(u8, new_center_x, icon_y, new_center_entry);
      }
      
      /* 绘制标签（仅中心图标）*/
      const MenuEntry* label_entry;
      int16_t label_center_x;
      if (eased_progress < 0.5f) {
        label_entry = center_entry;
        label_center_x = center_x + (int16_t)center_entry->w / 2;
      } else {
        label_entry = &s_entries[s_anim.to_idx];
        label_center_x = CENTER_X - offset + (80 * s_anim.direction);
      }
      
      /* === 右侧页面指示器（iOS风格小圆点，竖向排列）=== */
      uint8_t dot_radius = 2;      /* 圆点半径 */
      uint8_t dot_spacing = 8;     /* 圆点间距（竖向）*/
      uint8_t dots_x = 122;        /* X位置（右侧） */
      
      /* 计算起始Y（垂直居中）*/
      uint8_t total_height = (s_count - 1) * dot_spacing;
      uint8_t start_y = (64 - total_height) / 2;
      
      for (uint8_t i = 0; i < s_count; i++) {
        uint8_t dot_y = start_y + i * dot_spacing;
        
        if (i == s_anim.to_idx) {
          /* 目标页：实心圆（当前页）*/
          u8g2_DrawDisc(u8, dots_x, dot_y, dot_radius, U8G2_DRAW_ALL);
        } else {
          /* 其他页：空心圆 */
          u8g2_DrawCircle(u8, dots_x, dot_y, dot_radius, U8G2_DRAW_ALL);
        }
      }
      
      /* 绘制标签（底部居中）*/
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
      int label_w = u8g2_GetUTF8Width(u8, label_entry->label_utf8);
      int16_t label_x = label_center_x - label_w / 2;
      int16_t label_y = icon_y + label_entry->h + 18;  /* 往下移（12→18）*/
      if (label_x > -64 && label_x < 128) {
        u8g2_DrawUTF8(u8, label_x, label_y, label_entry->label_utf8);
      }
    } 
    /* === 静态模式：轮播视图（中心+左右预览）=== */
    else {
      /* 获取当前、左侧、右侧的图标索引 */
      uint8_t left_idx = get_cyclic_index(s_focus - 1);
      uint8_t center_idx = s_focus;
      uint8_t right_idx = get_cyclic_index(s_focus + 1);
      
      const MenuEntry* left_entry = &s_entries[left_idx];
      const MenuEntry* center_entry = &s_entries[center_idx];
      const MenuEntry* right_entry = &s_entries[right_idx];
      
      /* 计算各图标的X位置 */
      int16_t center_x = CENTER_X - (int16_t)center_entry->w / 2;
      int16_t left_x = CENTER_X - (int16_t)left_entry->w / 2 - 80;   /* 左侧：中心-80 */
      int16_t right_x = CENTER_X - (int16_t)right_entry->w / 2 + 80; /* 右侧：中心+80 */
      
      /* 绘制左侧图标（部分显示）*/
      draw_side_icon(u8, left_x, icon_y, left_entry, 1);
      
      /* 绘制右侧图标（部分显示）*/
      draw_side_icon(u8, right_x, icon_y, right_entry, 0);
      
      /* 绘制中心图标（带边框高亮）*/
      draw_icon_with_frame(u8, center_x, icon_y, center_entry);
      
      /* === 右侧页面指示器（iOS风格小圆点，竖向排列）=== */
      uint8_t dot_radius = 2;      /* 圆点半径 */
      uint8_t dot_spacing = 8;     /* 圆点间距（竖向）*/
      uint8_t dots_x = 122;        /* X位置（右侧） */
      
      /* 计算起始Y（垂直居中）*/
      uint8_t total_height = (s_count - 1) * dot_spacing;
      uint8_t start_y = (64 - total_height) / 2;
      
      for (uint8_t i = 0; i < s_count; i++) {
        uint8_t dot_y = start_y + i * dot_spacing;
        
        if (i == s_focus) {
          /* 当前页：实心圆 */
          u8g2_DrawDisc(u8, dots_x, dot_y, dot_radius, U8G2_DRAW_ALL);
        } else {
          /* 其他页：空心圆 */
          u8g2_DrawCircle(u8, dots_x, dot_y, dot_radius, U8G2_DRAW_ALL);
        }
      }
      
      /* 绘制标签（底部居中）*/
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
      int label_w = u8g2_GetUTF8Width(u8, center_entry->label_utf8);
      int16_t label_x = CENTER_X - label_w / 2;
      int16_t label_y = icon_y + center_entry->h + 18;  /* 往下移（12→18）*/
      u8g2_DrawUTF8(u8, label_x, label_y, center_entry->label_utf8);
    }
  } else {
    /* =============== 二级菜单：美化版（简洁） =============== */
    const MenuEntry* e = &s_entries[s_focus];
    uint8_t cnt = (s_focus < (uint8_t)sizeof(s_child_counts)) ? s_child_counts[s_focus] : 0;
    if (cnt == 0) cnt = 1;

    /* === 1. 绘制顶部标题栏（正常显示） === */
    u8g2_SetDrawColor(u8, 1);
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
    u8g2_DrawUTF8(u8, 2, 12, e->label_utf8);  /* 标题文字 */
    
    /* 标题栏右侧显示数量指示器 */
    char indicator[8];
    snprintf(indicator, sizeof(indicator), "%u/%u", s_list_focus + 1, cnt);
    int ind_w = u8g2_GetStrWidth(u8, indicator);
    u8g2_SetFont(u8, u8g2_font_6x10_tf);
    u8g2_DrawStr(u8, 128 - ind_w - 2, 11, indicator);
    
    /* === 2. 绘制列表项（卡片式设计，每次最多显示2项） === */
    const uint8_t start_y = 20;
    const uint8_t item_h = 19;  /* 每项高度 */
    const uint8_t max_visible = 2;  /* 每次最多显示2项 */
    uint8_t visible_start;  /* 可见窗口起始索引 */
    uint8_t visible_end;    /* 可见窗口结束索引 */
    uint8_t screen_idx;     /* 屏幕上的索引（0或1） */
    
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
    
    /* 计算可见窗口范围 */
    if (s_list_focus < max_visible) {
      /* 焦点在前面，从0开始显示 */
      visible_start = 0;
    } else {
      /* 焦点在后面，窗口跟随焦点 */
      visible_start = s_list_focus - (max_visible - 1);
    }
    visible_end = visible_start + max_visible;
    if (visible_end > cnt) {
      visible_end = cnt;
      /* 如果项数不足max_visible，调整起始位置 */
      if (cnt > max_visible) {
        visible_start = cnt - max_visible;
      } else {
        visible_start = 0;
      }
    }
    
    /* 只绘制可见窗口内的项 */
    screen_idx = 0;
    for (uint8_t i = visible_start; i < visible_end; ++i) {
      char namebuf[32];
      uint8_t y_top = start_y + screen_idx * item_h;
      uint8_t y_text = y_top + 13;
      screen_idx++;
      
      /* 生成子项名称（去掉箭头） */
      if (s_focus == 0) {  /* 指纹解锁 */
        if (i == 0) snprintf(namebuf, sizeof(namebuf), "\xE6\x8C\x87\xE7\xBA\xB9\xE8\xA7\xA3\xE9\x94\x81");  /* 指纹解锁 */
        else if (i == 1) snprintf(namebuf, sizeof(namebuf), "\xE5\xBD\x95\xE5\x85\xA5\xE6\x8C\x87\xE7\xBA\xB9");  /* 录入指纹 */
        else if (i == 2) snprintf(namebuf, sizeof(namebuf), "\xE6\x9F\xA5\xE7\x9C\x8B\xE6\x8C\x87\xE7\xBA\xB9");  /* 查看指纹 */
        else snprintf(namebuf, sizeof(namebuf), "\xE5\x88\xA0\xE9\x99\xA4\xE6\x8C\x87\xE7\xBA\xB9");  /* 删除指纹 */
      } else if (s_focus == 1) {  /* NFC解锁 */
        if (i == 0) snprintf(namebuf, sizeof(namebuf), "NFC\xE9\xAA\x8C\xE8\xAF\x81");  /* NFC验证 */
        else if (i == 1) snprintf(namebuf, sizeof(namebuf), "\xE5\xBD\x95\xE5\x85\xA5NFC\xE5\x8D\xA1");  /* 录入NFC卡 */
        else snprintf(namebuf, sizeof(namebuf), "\xE6\x9F\xA5\xE7\x9C\x8BNFC\xE5\x8D\xA1");  /* 查看NFC卡 */
      } else if (s_focus == 2) {  /* PIN解锁 */
        if (i == 0) snprintf(namebuf, sizeof(namebuf), "\xE8\xBE\x93\xE5\x85\xA5\xE5\xAF\x86\xE7\xA0\x81");  /* 输入密码 */
        else snprintf(namebuf, sizeof(namebuf), "\xE4\xBF\xAE\xE6\x94\xB9\xE5\xAF\x86\xE7\xA0\x81");  /* 修改密码 */
      } else {  /* 恢复出厂设置 */
        snprintf(namebuf, sizeof(namebuf), "\xE7\xA1\xAE\xE8\xAE\xA4\xE6\x81\xA2\xE5\xA4\x8D");  /* 确认恢复 */
      }

      if (i == s_list_focus) {
        /* === 选中项：圆角矩形边框 + 反色 === */
        u8g2_SetDrawColor(u8, 1);
        u8g2_DrawRFrame(u8, 2, y_top, 120, item_h - 2, 4);  /* 圆角边框 */
        u8g2_DrawBox(u8, 3, y_top + 1, 118, item_h - 4);    /* 填充背景 */
        u8g2_SetDrawColor(u8, 0);  /* 白字 */
        u8g2_DrawUTF8(u8, 10, y_text, namebuf);
        
        /* 在选中项左侧绘制小圆点标记 */
        u8g2_DrawDisc(u8, 7, y_top + (item_h / 2), 2, U8G2_DRAW_ALL);
        
        u8g2_SetDrawColor(u8, 1);  /* 恢复 */
      } else {
        /* === 普通项：仅绘制文本 === */
        u8g2_DrawUTF8(u8, 10, y_text, namebuf);
      }
    }
    
    /* === 3. 右侧滚动条指示器 === */
    if (cnt > max_visible) {  /* 只有超过可见项数时才显示滚动条 */
      uint8_t scrollbar_x = 125;
      uint8_t scrollbar_y_start = 18;
      uint8_t scrollbar_h = 42;
      uint8_t thumb_h = scrollbar_h / cnt;
      if (thumb_h < 5) thumb_h = 5;
      uint8_t thumb_y = scrollbar_y_start + (s_list_focus * (scrollbar_h - thumb_h)) / (cnt - 1);
      
      /* 绘制滚动条滑块（实心圆角矩形） */
      u8g2_DrawRBox(u8, scrollbar_x - 1, thumb_y, 3, thumb_h, 1);
    }
    
    /* === 4. 底部操作提示 === */
    u8g2_SetFont(u8, u8g2_font_5x7_tf);
    u8g2_DrawStr(u8, 2, 63, "UP/DN:Move #:OK *:Back");
  }

  u8g2_SendBuffer(u8);
}
