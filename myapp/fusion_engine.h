#ifndef __FUSION_ENGINE_H__
#define __FUSION_ENGINE_H__

#include <stdint.h>

/* ========== 认证模态枚举 ========== */
typedef enum {
    MODALITY_FINGERPRINT = 0,   // 指纹认证
    MODALITY_NFC = 1,           // NFC 认证
    MODALITY_PIN = 2,           // PIN 认证
    MODALITY_COUNT = 3          // 模态总数
} Modality_t;

/* ========== 认证结果枚举 ========== */
typedef enum {
    AUTH_RESULT_NONE = 0,       // 未认证
    AUTH_RESULT_SUCCESS = 1,    // 认证成功
    AUTH_RESULT_FAILED = 2,     // 认证失败
} AuthResult_t;

/* ========== 融合决策枚举 ========== */
typedef enum {
    DECISION_NONE = 0,          // 无决策（等待更多输入）
    DECISION_GRANT = 1,         // 授权通过（开锁）
    DECISION_DENY = 2,          // 拒绝访问
} FusionDecision_t;

/* ========== 认证事件结构 ========== */
typedef struct {
    Modality_t modality;        // 认证模态
    AuthResult_t result;        // 认证结果
    float confidence;           // 置信度（0.0 - 1.0）
    uint32_t timestamp;         // 时间戳（ms）
    uint16_t user_id;           // 用户ID（如果成功）
} AuthEvent_t;

/* ========== 融合引擎状态 ========== */
typedef struct {
    AuthResult_t modality_results[MODALITY_COUNT];     // 各模态最新结果
    float modality_confidence[MODALITY_COUNT];         // 各模态置信度
    uint32_t modality_timestamp[MODALITY_COUNT];       // 各模态时间戳
    uint16_t modality_user_id[MODALITY_COUNT];         // 各模态用户ID
    
    FusionDecision_t decision;                         // 最终决策
    uint32_t decision_timestamp;                       // 决策时间戳
    
    uint32_t fusion_window_ms;                         // 融合时间窗口（ms）
    float threshold_grant;                             // 授权阈值
    float threshold_deny;                              // 拒绝阈值
} FusionEngine_t;

/* ========== 初始化和配置 ========== */

/**
 * @brief 初始化融合引擎
 */
void FusionEngine_Init(void);

/**
 * @brief 重置融合引擎状态（清除所有认证结果）
 */
void FusionEngine_Reset(void);

/**
 * @brief 设置融合参数
 * @param window_ms 融合时间窗口（ms）
 * @param threshold_grant 授权阈值（0.0-1.0）
 * @param threshold_deny 拒绝阈值（0.0-1.0）
 */
void FusionEngine_SetParameters(uint32_t window_ms, float threshold_grant, float threshold_deny);

/* ========== 认证事件输入 ========== */

/**
 * @brief 提交认证事件到融合引擎
 * @param event 认证事件
 */
void FusionEngine_SubmitAuth(const AuthEvent_t* event);

/**
 * @brief 便捷函数：提交指纹认证结果
 * @param result 认证结果
 * @param confidence 置信度（0.0-1.0）
 * @param user_id 用户ID（如果成功）
 */
void FusionEngine_SubmitFingerprint(AuthResult_t result, float confidence, uint16_t user_id);

/**
 * @brief 便捷函数：提交 NFC 认证结果
 * @param result 认证结果
 * @param confidence 置信度（0.0-1.0）
 * @param user_id 用户ID（如果成功）
 */
void FusionEngine_SubmitNFC(AuthResult_t result, float confidence, uint16_t user_id);

/**
 * @brief 便捷函数：提交 PIN 认证结果
 * @param result 认证结果
 * @param confidence 置信度（0.0-1.0）
 */
void FusionEngine_SubmitPIN(AuthResult_t result, float confidence);

/* ========== 融合决策 ========== */

/**
 * @brief 执行融合决策（周期性调用）
 * @return 当前融合决策
 */
FusionDecision_t FusionEngine_MakeDecision(void);

/**
 * @brief 获取当前融合决策
 * @return 当前融合决策
 */
FusionDecision_t FusionEngine_GetDecision(void);

/**
 * @brief 获取融合分数（综合置信度）
 * @return 融合分数（0.0-1.0）
 */
float FusionEngine_GetScore(void);

/* ========== 状态查询 ========== */

/**
 * @brief 检查是否有新决策
 * @return 1: 有新决策, 0: 无新决策
 */
uint8_t FusionEngine_HasNewDecision(void);

/**
 * @brief 获取决策的时间戳
 * @return 决策时间戳（ms）
 */
uint32_t FusionEngine_GetDecisionTimestamp(void);

/**
 * @brief 获取认证的用户ID（如果有共识）
 * @param user_id 输出：用户ID
 * @return 1: 有共识, 0: 无共识
 */
uint8_t FusionEngine_GetConsensusUserID(uint16_t* user_id);

#endif /* __FUSION_ENGINE_H__ */

