#include "fusion_engine.h"
#include "uart_protocol.h"  // 通信协议
#include "stm32f4xx_hal.h"
#include "usart.h"
#include "usart_app.h"
#include <string.h>
#include <math.h>
#include <stdio.h>

/* ========== 全局融合引擎实例 ========== */
static FusionEngine_t g_fusion_engine;

/* ========== 配置参数 ========== */
#define DEFAULT_FUSION_WINDOW_MS   60000  // 默认融合窗口60秒（1分钟）
#define DEFAULT_THRESHOLD_GRANT    0.45f  // 默认授权阈值45%（平衡安全性与便利性）
#define DEFAULT_THRESHOLD_DENY     0.30f  // 默认拒绝阈值30%

/* 各模态权重（可动态调整）*/
static float g_modality_weights[MODALITY_COUNT] = {
    0.50f,  // 指纹权重 50%（生物特征，较难伪造，优先级最高）
    0.30f,  // NFC 权重 30%（物理凭证，可能丢失/被盗）
    0.20f   // PIN 权重 20%（知识因素，辅助作用，提升融合体验）
};

/* 决策标志 */
static uint8_t g_new_decision = 0;

/* 缓存最后的融合分数（用于显示，避免时间窗口过期后变0） */
static float g_last_score = 0.0f;

/* ========== 私有函数声明 ========== */
static float CalculateFusionScore(uint32_t current_time);

/* ========== 初始化和配置 ========== */

/**
 * @brief 初始化融合引擎
 */
void FusionEngine_Init(void)
{
    memset(&g_fusion_engine, 0, sizeof(FusionEngine_t));
    
    /* 设置默认参数 */
    g_fusion_engine.fusion_window_ms = DEFAULT_FUSION_WINDOW_MS;
    g_fusion_engine.threshold_grant = DEFAULT_THRESHOLD_GRANT;
    g_fusion_engine.threshold_deny = DEFAULT_THRESHOLD_DENY;
    
    /* 初始化所有模态为未认证 */
    for (int i = 0; i < MODALITY_COUNT; i++) {
        g_fusion_engine.modality_results[i] = AUTH_RESULT_NONE;
        g_fusion_engine.modality_confidence[i] = 0.0f;
        g_fusion_engine.modality_timestamp[i] = 0;
        g_fusion_engine.modality_user_id[i] = 0xFFFF;  // 无效ID
    }
    
    g_fusion_engine.decision = DECISION_NONE;
    g_fusion_engine.decision_timestamp = 0;
    g_new_decision = 0;
    g_last_score = 0.0f;  /* 初始化时清除缓存分数 */
}

/**
 * @brief 重置融合引擎状态
 */
void FusionEngine_Reset(void)
{
    /* 清除所有认证结果 */
    for (int i = 0; i < MODALITY_COUNT; i++) {
        g_fusion_engine.modality_results[i] = AUTH_RESULT_NONE;
        g_fusion_engine.modality_confidence[i] = 0.0f;
        g_fusion_engine.modality_timestamp[i] = 0;
        g_fusion_engine.modality_user_id[i] = 0xFFFF;
    }
    
    g_fusion_engine.decision = DECISION_NONE;
    g_fusion_engine.decision_timestamp = 0;
    g_new_decision = 0;
    /* 注意：不清空 g_last_score，让用户看完成功界面上的分数 */
}

/**
 * @brief 设置融合参数
 */
void FusionEngine_SetParameters(uint32_t window_ms, float threshold_grant, float threshold_deny)
{
    g_fusion_engine.fusion_window_ms = window_ms;
    g_fusion_engine.threshold_grant = threshold_grant;
    g_fusion_engine.threshold_deny = threshold_deny;
}

/* ========== 认证事件输入 ========== */

/**
 * @brief 提交认证事件到融合引擎
 */
void FusionEngine_SubmitAuth(const AuthEvent_t* event)
{
    if (event == NULL || event->modality >= MODALITY_COUNT) {
        return;
    }
    
    /* 更新模态状态 */
    g_fusion_engine.modality_results[event->modality] = event->result;
    g_fusion_engine.modality_confidence[event->modality] = event->confidence;
    g_fusion_engine.modality_timestamp[event->modality] = event->timestamp;
    g_fusion_engine.modality_user_id[event->modality] = event->user_id;
}

/**
 * @brief 便捷函数：提交指纹认证结果
 */
void FusionEngine_SubmitFingerprint(AuthResult_t result, float confidence, uint16_t user_id)
{
    AuthEvent_t event = {
        .modality = MODALITY_FINGERPRINT,
        .result = result,
        .confidence = confidence,
        .timestamp = HAL_GetTick(),
        .user_id = user_id
    };
    FusionEngine_SubmitAuth(&event);
    
    /* 缓存分数（简化日志避免UART阻塞） */
    g_last_score = CalculateFusionScore(HAL_GetTick());
    my_printf(&huart1, "[FUSION] FP=%d id=%u score=%.2f\r\n", result, user_id, g_last_score);
    
    /* 发送认证事件到 ESP32/上位机 */
    FusionDecision_t decision = FusionEngine_GetDecision();
    Protocol_SendAuthEvent(AUTH_TYPE_FINGERPRINT, user_id, 
                          (result == AUTH_RESULT_SUCCESS) ? 1 : 0,
                          confidence, g_last_score, decision);
}

/**
 * @brief 便捷函数：提交 NFC 认证结果
 */
void FusionEngine_SubmitNFC(AuthResult_t result, float confidence, uint16_t user_id)
{
    AuthEvent_t event = {
        .modality = MODALITY_NFC,
        .result = result,
        .confidence = confidence,
        .timestamp = HAL_GetTick(),
        .user_id = user_id
    };
    FusionEngine_SubmitAuth(&event);
    
    /* 缓存分数（简化日志避免UART阻塞和栈溢出） */
    g_last_score = CalculateFusionScore(HAL_GetTick());
    my_printf(&huart1, "[FUSION] NFC=%d id=%u score=%.2f\r\n", result, user_id, g_last_score);
    
    /* 发送认证事件到 ESP32/上位机 */
    FusionDecision_t decision = FusionEngine_GetDecision();
    Protocol_SendAuthEvent(AUTH_TYPE_NFC, user_id, 
                          (result == AUTH_RESULT_SUCCESS) ? 1 : 0,
                          confidence, g_last_score, decision);
}

/**
 * @brief 便捷函数：提交 PIN 认证结果
 */
void FusionEngine_SubmitPIN(AuthResult_t result, float confidence)
{
    AuthEvent_t event = {
        .modality = MODALITY_PIN,
        .result = result,
        .confidence = confidence,
        .timestamp = HAL_GetTick(),
        .user_id = 0  // PIN 不关联用户ID
    };
    FusionEngine_SubmitAuth(&event);
    
    /* 缓存分数（简化日志避免UART阻塞） */
    g_last_score = CalculateFusionScore(HAL_GetTick());
    my_printf(&huart1, "[FUSION] PIN=%d score=%.2f\r\n", result, g_last_score);
    
    /* 发送认证事件到 ESP32/上位机 */
    FusionDecision_t decision = FusionEngine_GetDecision();
    Protocol_SendAuthEvent(AUTH_TYPE_PIN, 0, 
                          (result == AUTH_RESULT_SUCCESS) ? 1 : 0,
                          confidence, g_last_score, decision);
}

/* ========== 融合决策算法 ========== */

/**
 * @brief 检查认证结果是否在时间窗口内有效
 */
static uint8_t IsAuthValid(uint32_t auth_timestamp, uint32_t current_time, uint32_t window_ms)
{
    if (auth_timestamp == 0) {
        return 0;  // 从未认证
    }
    
    uint32_t elapsed = current_time - auth_timestamp;
    return (elapsed <= window_ms);
}

/**
 * @brief 计算融合分数
 */
static float CalculateFusionScore(uint32_t current_time)
{
    float total_score = 0.0f;
    float total_weight = 0.0f;
    
    for (int i = 0; i < MODALITY_COUNT; i++) {
        /* 检查是否在时间窗口内 */
        if (!IsAuthValid(g_fusion_engine.modality_timestamp[i], 
                        current_time, 
                        g_fusion_engine.fusion_window_ms)) {
            continue;  // 超时，不参与融合
        }
        
        /* 检查是否有认证结果 */
        if (g_fusion_engine.modality_results[i] == AUTH_RESULT_NONE) {
            continue;  // 未认证，不参与融合
        }
        
        /* 计算该模态的贡献 */
        float modality_score = 0.0f;
        
        if (g_fusion_engine.modality_results[i] == AUTH_RESULT_SUCCESS) {
            /* 成功：正向贡献 */
            modality_score = g_fusion_engine.modality_confidence[i];
        } else if (g_fusion_engine.modality_results[i] == AUTH_RESULT_FAILED) {
            /* 失败：负向贡献 */
            modality_score = -g_fusion_engine.modality_confidence[i];
        }
        
        /* 加权累加 */
        total_score += g_modality_weights[i] * modality_score;
        total_weight += g_modality_weights[i];
    }
    
    /* 归一化到 [-1.0, 1.0] */
    if (total_weight > 0.0f) {
        return total_score / total_weight;
    }
    
    return 0.0f;  // 无有效输入
}

/**
 * @brief 检查用户ID一致性
 */
static uint8_t CheckUserIDConsistency(uint16_t* consensus_user_id)
{
    uint16_t first_valid_id = 0xFFFF;
    uint8_t has_valid_id = 0;
    uint32_t current_time = HAL_GetTick();
    
    /* 只检查指纹和NFC（PIN没有用户ID） */
    for (int i = 0; i < MODALITY_NFC + 1; i++) {
        /* 检查是否在时间窗口内且成功 */
        if (IsAuthValid(g_fusion_engine.modality_timestamp[i], 
                       current_time, 
                       g_fusion_engine.fusion_window_ms) &&
            g_fusion_engine.modality_results[i] == AUTH_RESULT_SUCCESS) {
            
            uint16_t user_id = g_fusion_engine.modality_user_id[i];
            
            if (user_id != 0xFFFF) {
                if (!has_valid_id) {
                    /* 第一个有效ID */
                    first_valid_id = user_id;
                    has_valid_id = 1;
                } else {
                    /* 检查一致性 */
                    if (user_id != first_valid_id) {
                        return 0;  // 不一致，拒绝
                    }
                }
            }
        }
    }
    
    if (has_valid_id && consensus_user_id != NULL) {
        *consensus_user_id = first_valid_id;
    }
    
    return has_valid_id;
}

/**
 * @brief 执行融合决策
 */
FusionDecision_t FusionEngine_MakeDecision(void)
{
    uint32_t current_time = HAL_GetTick();
    
    /* 计算融合分数 */
    float fusion_score = CalculateFusionScore(current_time);
    
    /* 跟踪上次的决策和分数，只在变化时输出（减少串口输出，避免影响按键） */
    static FusionDecision_t last_decision = DECISION_NONE;
    static float last_score = 0.0f;
    uint8_t score_changed = (fusion_score != last_score);
    
    /* 根据融合分数做决策 */
    FusionDecision_t new_decision = DECISION_NONE;
    
    if (fusion_score >= g_fusion_engine.threshold_grant) {
        /* 融合分数足够高，检查用户ID一致性 */
        uint16_t consensus_user_id = 0xFFFF;
        
        if (CheckUserIDConsistency(&consensus_user_id)) {
            /* 有一致的用户ID，授权通过 */
            new_decision = DECISION_GRANT;
            if (new_decision != last_decision) {
                my_printf(&huart1, "[FUSION] GRANT: score=%.2f uid=%u\r\n", fusion_score, consensus_user_id);
            }
        } else {
            /* 用户ID不一致，拒绝 */
            new_decision = DECISION_DENY;
            if (new_decision != last_decision) {
                my_printf(&huart1, "[FUSION] DENY: UserID mismatch\r\n");
            }
        }
    } else if (fusion_score <= -g_fusion_engine.threshold_deny) {
        /* 融合分数太低，拒绝 */
        new_decision = DECISION_DENY;
        if (new_decision != last_decision) {
            my_printf(&huart1, "[FUSION] DENY: score=%.2f too low\r\n", fusion_score);
        }
    } else {
        /* 分数在中间区域，等待更多输入 */
        new_decision = DECISION_NONE;
        /* NONE状态不输出，避免刷屏 */
    }
    
    /* 只在分数变化时显示详细状态（用于调试） */
    if (score_changed && fusion_score > 0.0f) {
        my_printf(&huart1, "[FUSION] Score=%.2f", fusion_score);
        for (int i = 0; i < MODALITY_COUNT; i++) {
            if (g_fusion_engine.modality_results[i] == AUTH_RESULT_SUCCESS) {
                const char* name[] = {"FP", "NFC", "PIN"};
                my_printf(&huart1, " %s:%.2f", name[i], g_fusion_engine.modality_confidence[i]);
            }
        }
        my_printf(&huart1, "\r\n");
    }
    
    /* 更新决策状态 */
    if (new_decision != DECISION_NONE && new_decision != g_fusion_engine.decision) {
        g_fusion_engine.decision = new_decision;
        g_fusion_engine.decision_timestamp = current_time;
        g_new_decision = 1;
    }
    
    last_decision = new_decision;
    last_score = fusion_score;
    
    return g_fusion_engine.decision;
}

/**
 * @brief 获取当前融合决策
 */
FusionDecision_t FusionEngine_GetDecision(void)
{
    return g_fusion_engine.decision;
}

/**
 * @brief 获取融合分数
 */
float FusionEngine_GetScore(void)
{
    /* 返回缓存的分数，避免时间窗口过期后显示0% */
    return g_last_score;
}

/* ========== 状态查询 ========== */

/**
 * @brief 检查是否有新决策
 */
uint8_t FusionEngine_HasNewDecision(void)
{
    if (g_new_decision) {
        g_new_decision = 0;  // 清除标志
        return 1;
    }
    return 0;
}

/**
 * @brief 获取决策的时间戳
 */
uint32_t FusionEngine_GetDecisionTimestamp(void)
{
    return g_fusion_engine.decision_timestamp;
}

/**
 * @brief 获取认证的用户ID
 */
uint8_t FusionEngine_GetConsensusUserID(uint16_t* user_id)
{
    return CheckUserIDConsistency(user_id);
}

