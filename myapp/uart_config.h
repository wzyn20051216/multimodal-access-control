/**
 * @file uart_config.h
 * @brief 上位机配置参数接收和应用
 */

#ifndef UART_CONFIG_H
#define UART_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "uart_protocol.h"  // 引用已有的FusionDecision_t定义

/* 融合配置参数结构 */
typedef struct {
    float threshold_grant;      // 授权阈值 (0.0-1.0)
    float threshold_deny;       // 拒绝阈值 (0.0-1.0)
    float weight_fingerprint;   // 指纹权重 (0.0-1.0)
    float weight_nfc;          // NFC权重 (0.0-1.0)
    float weight_pin;          // PIN权重 (0.0-1.0)
} FusionConfig;

/* 全局配置 */
extern FusionConfig g_fusion_config;

/* 函数声明 */
int Config_ParseCommand(const char *line, char *response_buf, int buf_size);
const FusionConfig* Config_GetFusionConfig(void);
float Config_CalculateFusionScore(float fp_conf, float nfc_conf, float pin_conf);
FusionDecision_t Config_MakeDecision(float fusion_score);
void Config_PrintCurrent(char *buffer, int buf_size);

#ifdef __cplusplus
}
#endif

#endif /* UART_CONFIG_H */

