#include "nfc_app.h"
#include "mydefine.h"
#include "fusion_engine.h"  /* 融合决策引擎 */

/* ========== 私有变量 ========== */
static NfcState_t s_state = NFC_STATE_IDLE;        // 当前状态
static uint32_t s_success_time = 0;                // 成功/失败提示时间戳
static uint8_t s_was_success = 0;                  // 标记是否有成功操作（用于返回主界面）
static uint8_t s_is_enroll_mode = 0;               // 标记是否是添加模式（添加模式返回二级菜单）

/* 已授权卡片列表（简化版，存储UID）*/
static uint8_t s_card_uid_list[MAX_NFC_CARDS][4];  // 存储UID（4字节）
static uint8_t s_card_count = 0;                   // 当前已授权卡片数量

/* 临时变量 */
static char s_message[32] = {0};                   // 临时消息缓冲区
static char s_draw_buffer[64] = {0};               // 绘图缓冲区
static uint8_t s_last_card_uid[4] = {0};           // 上一张读取的卡片UID（用于去重）
static uint8_t s_has_last_card = 0;                // 是否有上次读取的卡片

/* ========== 私有函数声明 ========== */
static uint8_t is_card_authorized(const uint8_t *uid);
static uint8_t add_card_to_list(const uint8_t *uid);
static void print_card_list(void);

/* ========== 检查卡片是否已授权 ========== */
static uint8_t is_card_authorized(const uint8_t *uid)
{
    for (uint8_t i = 0; i < s_card_count; i++) {
        if (memcmp(s_card_uid_list[i], uid, 4) == 0) {
            return 1;  // 找到匹配的UID
        }
    }
    return 0;  // 未找到
}

/* ========== 添加卡片到授权列表 ========== */
static uint8_t add_card_to_list(const uint8_t *uid)
{
    if (s_card_count >= MAX_NFC_CARDS) {
        my_printf(&huart1, "[NFC] Card list full\r\n");
        return 0;
    }
    
    // 检查是否已存在
    if (is_card_authorized(uid)) {
        my_printf(&huart1, "[NFC] Card already exists\r\n");
        return 0;
    }
    
    // 添加到列表
    memcpy(s_card_uid_list[s_card_count], uid, 4);
    s_card_count++;
    
    my_printf(&huart1, "[NFC] Card added: %u/%u\r\n", s_card_count, MAX_NFC_CARDS);
    return 1;
}

/* ========== 打印卡片列表 ========== */
static void print_card_list(void)
{
    my_printf(&huart1, "[NFC] Authorized cards (%u):\r\n", s_card_count);
    for (uint8_t i = 0; i < s_card_count; i++) {
        my_printf(&huart1, "  [%u] UID: %02X %02X %02X %02X\r\n", i + 1,
                  s_card_uid_list[i][0], s_card_uid_list[i][1],
                  s_card_uid_list[i][2], s_card_uid_list[i][3]);
    }
}

/* ========== 初始化 ========== */
void NfcApp_Init(void)
{
    s_state = NFC_STATE_IDLE;
    s_card_count = 0;
    s_was_success = 0;
    s_has_last_card = 0;
    memset(s_last_card_uid, 0, sizeof(s_last_card_uid));
    
    // 初始化NFC驱动
    XH3650_Init();
    
    my_printf(&huart1, "[NFC] App init done\r\n");
}

/* ========== 任务函数（状态机）========== */
void NfcApp_Task(void)
{
    static uint32_t s_last_read_time = 0;     // 上次读卡时间
    static uint32_t s_duplicate_count = 0;    // 重复检测计数
    const uint32_t READ_INTERVAL = 300;       // 读卡间隔（ms）- 降低频率避免阻塞
    const uint32_t DUPLICATE_INTERVAL = 1000; // 检测到重复卡时的间隔（ms）
    
    if (s_state == NFC_STATE_IDLE) {
        s_duplicate_count = 0;  // 重置重复计数
        return;  // 未激活，不处理
    }
    
    switch (s_state) {
        case NFC_STATE_WAIT_CARD:
        {
            // 降低读卡频率，避免一直阻塞（每300ms读一次）
            if (HAL_GetTick() - s_last_read_time < READ_INTERVAL) {
                break;  // 未到读卡时间，跳过
            }
            s_last_read_time = HAL_GetTick();
            
            // 检测卡片
            CardInfo_t card;
            XH3650_Status_t status = XH3650_ReadCardID(&card, 1);  // 开启蜂鸣
            
            if (status == XH3650_OK) {
                // 成功读取卡片
                s_state = NFC_STATE_READING;
                
                // 验证UID是否在白名单中，并查找卡片索引
                uint16_t card_index = 0xFFFF;
                uint8_t is_authorized = 0;
                
                for (uint8_t i = 0; i < s_card_count; i++) {
                    if (memcmp(s_card_uid_list[i], card.uid, 4) == 0) {
                        is_authorized = 1;
                        card_index = i;  // 找到卡片索引
                        break;
                    }
                }
                
                if (is_authorized) {
                    snprintf(s_message, sizeof(s_message), "Valid Card");
                    s_state = NFC_STATE_VERIFY_SUCCESS;
                    s_success_time = HAL_GetTick();
                    s_was_success = 1;
                    
                    /* 提交NFC认证成功到融合引擎 */
                    FusionEngine_SubmitNFC(AUTH_RESULT_SUCCESS, 0.95f, card_index);
                } else {
                    snprintf(s_message, sizeof(s_message), "Unauthorized");
                    s_state = NFC_STATE_VERIFY_FAIL;
                    s_success_time = HAL_GetTick();
                    
                    /* 提交NFC认证失败到融合引擎 */
                    FusionEngine_SubmitNFC(AUTH_RESULT_FAILED, 0.95f, 0xFFFF);
                }
            }
            break;
        }
        
        case NFC_STATE_VERIFY_SUCCESS:
        {
            // 验证成功后1秒自动退出到主界面
            if (HAL_GetTick() - s_success_time > NFC_SUCCESS_DISPLAY_TIME) {
                extern uint8_t g_ui_in_menu;
                g_ui_in_menu = 0;  // 退出到主界面，用户可继续其他认证（60秒融合窗口）
                s_state = NFC_STATE_IDLE;
            }
            break;
        }
        
        case NFC_STATE_VERIFY_FAIL:
        {
            // 失败后2秒返回等待
            if (HAL_GetTick() - s_success_time > NFC_FAIL_DISPLAY_TIME) {
                s_state = NFC_STATE_WAIT_CARD;
            }
            break;
        }
        
        case NFC_STATE_ADD_CARD:
        {
            // 动态调整读卡间隔：检测到重复卡时增加间隔，减少阻塞
            uint32_t current_interval = (s_duplicate_count > 0) ? DUPLICATE_INTERVAL : READ_INTERVAL;
            
            if (HAL_GetTick() - s_last_read_time < current_interval) {
                break;  // 未到读卡时间，跳过
            }
            s_last_read_time = HAL_GetTick();
            
            // 录入新卡
            CardInfo_t card;
            XH3650_Status_t status = XH3650_ReadCardID(&card, 1);
            
            if (status == XH3650_OK) {
                // 检查是否是同一张卡（避免重复读取）
                if (s_has_last_card && memcmp(s_last_card_uid, card.uid, 4) == 0) {
                    // 同一张卡，增加重复计数，降低读卡频率
                    s_duplicate_count++;
                    // 更新提示消息，让用户知道需要移开卡片
                    snprintf(s_message, sizeof(s_message), "Remove Card");
                    break;
                }
                
                // 记录当前卡片UID
                memcpy(s_last_card_uid, card.uid, 4);
                s_has_last_card = 1;
                s_duplicate_count = 0;  // 重置重复计数
                
                // 添加到授权列表
                if (add_card_to_list(card.uid)) {
                    snprintf(s_message, sizeof(s_message), "Added %u/%u", s_card_count, MAX_NFC_CARDS);
                    s_state = NFC_STATE_ADD_SUCCESS;
                    s_success_time = HAL_GetTick();
                    s_was_success = 1;
                } else {
                    snprintf(s_message, sizeof(s_message), "Duplicate");  // 更明确的提示
                    s_state = NFC_STATE_ADD_FAIL;
                    s_success_time = HAL_GetTick();
                }
            } else {
                // 读卡失败（可能卡片移开了），清除上次记录
                if (s_has_last_card) {
                    s_has_last_card = 0;
                    s_duplicate_count = 0;  // 重置重复计数
                    // 清空提示消息
                    s_message[0] = '\0';
                }
            }
            break;
        }
        
        case NFC_STATE_ADD_SUCCESS:
        {
            // 添加成功后1.5秒返回
            if (HAL_GetTick() - s_success_time > 1500) {
                s_state = NFC_STATE_ADD_CARD;  // 继续录入下一张
                s_last_read_time = HAL_GetTick();  // 重置读卡时间，避免立即读卡
            }
            break;
        }
        
        case NFC_STATE_ADD_FAIL:
        {
            // 添加失败后2秒返回
            if (HAL_GetTick() - s_success_time > NFC_FAIL_DISPLAY_TIME) {
                s_state = NFC_STATE_ADD_CARD;
                s_last_read_time = HAL_GetTick();  // 重置读卡时间，避免立即读卡
                // 注意：s_has_last_card 保持不变，这样可以继续忽略同一张卡
            }
            break;
        }
        
        default:
            break;
    }
}

/* ========== 启动NFC验证模式 ========== */
void NfcApp_StartVerify(void)
{
    s_state = NFC_STATE_WAIT_CARD;
    s_was_success = 0;
    s_is_enroll_mode = 0;  /* 验证模式 */
    my_printf(&huart1, "[NFC] Start verify mode\r\n");
}

/* ========== 启动NFC录入模式 ========== */
void NfcApp_StartEnroll(void)
{
    s_state = NFC_STATE_ADD_CARD;
    s_was_success = 0;
    s_is_enroll_mode = 1;  /* 添加模式 */
    s_has_last_card = 0;  // 清除上次卡片记录
    my_printf(&huart1, "[NFC] Start enroll mode\r\n");
}

/* ========== 启动删除模式 ========== */
void NfcApp_StartDelete(void)
{
    // TODO: 实现删除功能（可选）
    my_printf(&huart1, "[NFC] Delete function TODO\r\n");
}

/* ========== 查看卡片列表 ========== */
void NfcApp_StartViewList(void)
{
    s_state = NFC_STATE_VIEW_LIST;
    print_card_list();
}

/* ========== 取消操作 ========== */
void NfcApp_Cancel(void)
{
    extern uint8_t g_ui_in_menu;
    
    /* 添加模式：始终返回二级菜单 */
    if (s_is_enroll_mode) {
        g_ui_in_menu = 1;  // 返回二级菜单
    }
    /* 验证模式：成功后返回主界面，否则返回二级菜单 */
    else {
        if (s_was_success) {
            g_ui_in_menu = 0;  // 验证成功，返回主界面
        } else {
            g_ui_in_menu = 1;  // 验证失败，返回二级菜单
        }
    }
    
    s_state = NFC_STATE_IDLE;
    my_printf(&huart1, "[NFC] Cancelled\r\n");
}

/* ========== 检查是否激活 ========== */
uint8_t NfcApp_IsActive(void)
{
    return (s_state != NFC_STATE_IDLE);
}

/* ========== 获取当前状态 ========== */
NfcState_t NfcApp_GetState(void)
{
    return s_state;
}

/* ========== 获取卡片数量 ========== */
uint8_t NfcApp_GetCardCount(void)
{
    return s_card_count;
}

/* ========== 绘制NFC应用界面 ========== */
void NfcApp_Draw(u8g2_t* u8)
{
    uint8_t tw, cx;
    
    /* 检查参数 */
    if (!u8) return;
    
    u8g2_ClearBuffer(u8);
    
    // 设置字体
    u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
    
    switch (s_state) {
        case NFC_STATE_WAIT_CARD:
        {
            // 标题
            tw = u8g2_GetUTF8Width(u8, "NFC\xE9\xAA\x8C\xE8\xAF\x81");  /* "NFC验证" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 12, "NFC\xE9\xAA\x8C\xE8\xAF\x81");
            
            // 提示
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            tw = u8g2_GetUTF8Width(u8, "\xE8\xAF\xB7\xE5\x88\xB7\xE5\x8D\xA1...");  /* "请刷卡..." */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 35, "\xE8\xAF\xB7\xE5\x88\xB7\xE5\x8D\xA1...");
            
            // 显示已授权卡片数量
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "Cards: %u/%u", s_card_count, MAX_NFC_CARDS);
            u8g2_DrawStr(u8, 5, 60, s_draw_buffer);
            break;
        }
        
        case NFC_STATE_VERIFY_SUCCESS:
        {
            // 成功图标（大勾）
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            u8g2_DrawStr(u8, 50, 25, "OK");
            
            // 提示信息 - 根据融合决策动态显示
            {
                FusionDecision_t decision = FusionEngine_GetDecision();
                float fusion_score = FusionEngine_GetScore();
                const char* msg;
                
                if (decision == DECISION_GRANT) {
                    msg = "\xE6\x8E\x88\xE6\x9D\x83\xE9\x80\x9A\xE8\xBF\x87!";  /* "授权通过!" */
                } else if (decision == DECISION_DENY && fusion_score >= 0.90f) {
                    msg = "\xE8\xAF\xB7\xE8\xBE\x93\xE5\x85\xA5PIN";  /* "请输入PIN" */
                } else if (decision == DECISION_DENY) {
                    msg = "\xE8\xAE\xA4\xE8\xAF\x81\xE5\xA4\xB1\xE8\xB4\xA5!";  /* "认证失败!" */
                } else {
                    msg = "\xE7\xBB\xA7\xE7\xBB\xAD\xE8\xAE\xA4\xE8\xAF\x81";  /* "继续认证" */
                }
                
                u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
                tw = u8g2_GetUTF8Width(u8, msg);
                cx = (128 - tw) / 2;
                u8g2_DrawUTF8(u8, cx, 50, msg);
            }
            
            // 显示融合分数和决策状态
            {
                float fusion_score = FusionEngine_GetScore();
                FusionDecision_t decision = FusionEngine_GetDecision();
                /* 只显示正向分数[0.0, 1.0]，负数显示为0 */
                int score_percent = (fusion_score > 0.0f) ? (int)(fusion_score * 100.0f) : 0;
                
                u8g2_SetFont(u8, u8g2_font_6x10_tf);
                char fusion_str[16];
                const char* decision_icon = (decision == DECISION_GRANT) ? "OK" : 
                                           (decision == DECISION_DENY) ? "NO" : "->";
                snprintf(fusion_str, sizeof(fusion_str), "%s %d%%", decision_icon, score_percent);
                tw = u8g2_GetStrWidth(u8, fusion_str);
                cx = (128 - tw) / 2;
                u8g2_DrawStr(u8, cx, 62, fusion_str);
            }
            break;
        }
        
        case NFC_STATE_VERIFY_FAIL:
        {
            // 失败图标（X）
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            u8g2_DrawStr(u8, 50, 25, "X");
            
            // 提示信息
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE6\x9C\xAA\xE6\x8E\x88\xE6\x9D\x83\xE5\x8D\xA1\xE7\x89\x87");  /* "未授权卡片" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 50, "\xE6\x9C\xAA\xE6\x8E\x88\xE6\x9D\x83\xE5\x8D\xA1\xE7\x89\x87");
            break;
        }
        
        case NFC_STATE_ADD_CARD:
        {
            // 标题
            tw = u8g2_GetUTF8Width(u8, "\xE5\xBD\x95\xE5\x85\xA5NFC\xE5\x8D\xA1");  /* "录入NFC卡" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 12, "\xE5\xBD\x95\xE5\x85\xA5NFC\xE5\x8D\xA1");
            
            // 提示
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            tw = u8g2_GetUTF8Width(u8, "\xE8\xAF\xB7\xE5\x88\xB7\xE5\x8D\xA1...");  /* "请刷卡..." */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 35, "\xE8\xAF\xB7\xE5\x88\xB7\xE5\x8D\xA1...");
            
            // 进度
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "%u/%u", s_card_count, MAX_NFC_CARDS);
            u8g2_DrawStr(u8, 55, 60, s_draw_buffer);
            break;
        }
        
        case NFC_STATE_ADD_SUCCESS:
        {
            // 成功提示
            u8g2_SetFont(u8, u8g2_font_10x20_tf);
            u8g2_DrawStr(u8, 50, 25, "OK");
            
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE6\xB7\xBB\xE5\x8A\xA0\xE6\x88\x90\xE5\x8A\x9F");  /* "添加成功" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 45, "\xE6\xB7\xBB\xE5\x8A\xA0\xE6\x88\x90\xE5\x8A\x9F");
            
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            snprintf(s_draw_buffer, sizeof(s_draw_buffer), "%u/%u", s_card_count, MAX_NFC_CARDS);
            tw = u8g2_GetStrWidth(u8, s_draw_buffer);
            cx = (128 - tw) / 2;
            u8g2_DrawStr(u8, cx, 60, s_draw_buffer);
            break;
        }
        
        case NFC_STATE_VIEW_LIST:
        {
            // 显示卡片列表（简化版，显示前3张）
            u8g2_SetFont(u8, u8g2_font_wqy12_t_gb2312);
            tw = u8g2_GetUTF8Width(u8, "\xE5\xB7\xB2\xE6\x8E\x88\xE6\x9D\x83\xE5\x8D\xA1\xE7\x89\x87");  /* "已授权卡片" */
            cx = (128 - tw) / 2;
            u8g2_DrawUTF8(u8, cx, 12, "\xE5\xB7\xB2\xE6\x8E\x88\xE6\x9D\x83\xE5\x8D\xA1\xE7\x89\x87");
            
            u8g2_SetFont(u8, u8g2_font_6x10_tf);
            uint8_t display_count = (s_card_count > 3) ? 3 : s_card_count;
            for (uint8_t i = 0; i < display_count; i++) {
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "%u:%02X%02X%02X%02X", i + 1,
                         s_card_uid_list[i][0], s_card_uid_list[i][1],
                         s_card_uid_list[i][2], s_card_uid_list[i][3]);
                u8g2_DrawStr(u8, 5, 30 + i * 12, s_draw_buffer);
            }
            
            if (s_card_count > 3) {
                snprintf(s_draw_buffer, sizeof(s_draw_buffer), "... +%u more", s_card_count - 3);
                u8g2_DrawStr(u8, 5, 60, s_draw_buffer);
            } else if (s_card_count == 0) {
                u8g2_DrawStr(u8, 30, 35, "No cards");
            }
            break;
        }
        
        default:
            break;
    }
    
    u8g2_SendBuffer(u8);
}
