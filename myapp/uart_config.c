/**
 * @file uart_config.c
 * @brief 上位机配置参数接收和应用
 * @note 接收并应用从Python上位机发送的融合参数
 */

#include "uart_config.h"
#include "string.h"
#include "stdio.h"
#include "stdlib.h"

/* 全局配置参数 */
FusionConfig g_fusion_config = {
    .threshold_grant = 0.85f,       // 默认授权阈值
    .threshold_deny = 0.30f,        // 默认拒绝阈值
    .weight_fingerprint = 0.40f,    // 默认指纹权重
    .weight_nfc = 0.35f,            // 默认NFC权重
    .weight_pin = 0.25f             // 默认PIN权重
};

/**
 * @brief 解析配置命令
 * @param line 接收到的命令行
 * @param response_buf 响应消息缓冲区（可选，传NULL则不返回详细信息）
 * @param buf_size 缓冲区大小
 * @return 1成功, 0失败
 */
int Config_ParseCommand(const char *line, char *response_buf, int buf_size)
{
    if (strncmp(line, "SET_PARAM:", 10) != 0) {
        return 0;
    }
    
    char param_name[32];
    float param_value;
    
    // 解析格式: SET_PARAM:param_name=value
    if (sscanf(line + 10, "%31[^=]=%f", param_name, &param_value) != 2) {
        if (response_buf && buf_size > 0) {
            snprintf(response_buf, buf_size, "[配置] 解析失败: %s\r\n", line);
        }
        return 0;
    }
    
    // 应用参数
    if (strcmp(param_name, "threshold_grant") == 0) {
        if (param_value >= 0.0f && param_value <= 1.0f) {
            g_fusion_config.threshold_grant = param_value;
            if (response_buf && buf_size > 0) {
                snprintf(response_buf, buf_size, 
                    "[配置] ✓ 授权阈值已更新: %.2f\r\n", param_value);
            }
            return 1;
        }
    }
    else if (strcmp(param_name, "threshold_deny") == 0) {
        if (param_value >= 0.0f && param_value <= 1.0f) {
            g_fusion_config.threshold_deny = param_value;
            if (response_buf && buf_size > 0) {
                snprintf(response_buf, buf_size, 
                    "[配置] ✓ 拒绝阈值已更新: %.2f\r\n", param_value);
            }
            return 1;
        }
    }
    else if (strcmp(param_name, "weight_fingerprint") == 0) {
        if (param_value >= 0.0f && param_value <= 1.0f) {
            g_fusion_config.weight_fingerprint = param_value;
            if (response_buf && buf_size > 0) {
                snprintf(response_buf, buf_size, 
                    "[配置] ✓ 指纹权重已更新: %.2f\r\n", param_value);
            }
            return 1;
        }
    }
    else if (strcmp(param_name, "weight_nfc") == 0) {
        if (param_value >= 0.0f && param_value <= 1.0f) {
            g_fusion_config.weight_nfc = param_value;
            if (response_buf && buf_size > 0) {
                snprintf(response_buf, buf_size, 
                    "[配置] ✓ NFC权重已更新: %.2f\r\n", param_value);
            }
            return 1;
        }
    }
    else if (strcmp(param_name, "weight_pin") == 0) {
        if (param_value >= 0.0f && param_value <= 1.0f) {
            g_fusion_config.weight_pin = param_value;
            if (response_buf && buf_size > 0) {
                snprintf(response_buf, buf_size, 
                    "[配置] ✓ PIN权重已更新: %.2f\r\n", param_value);
            }
            return 1;
        }
    }
    
    // 未知参数或值超出范围
    if (response_buf && buf_size > 0) {
        snprintf(response_buf, buf_size, 
            "[配置] ✗ 参数错误: %s=%.2f\r\n", param_name, param_value);
    }
    return 0;
}

/**
 * @brief 获取当前融合配置
 * @return 配置结构体指针
 */
const FusionConfig* Config_GetFusionConfig(void)
{
    return &g_fusion_config;
}

/**
 * @brief 计算融合得分
 * @param fp_conf 指纹置信度 (0.0-1.0)
 * @param nfc_conf NFC置信度 (0.0-1.0)
 * @param pin_conf PIN置信度 (0.0-1.0)
 * @return 融合得分 (0.0-1.0)
 */
float Config_CalculateFusionScore(float fp_conf, float nfc_conf, float pin_conf)
{
    float score = 0.0f;
    
    score += fp_conf * g_fusion_config.weight_fingerprint;
    score += nfc_conf * g_fusion_config.weight_nfc;
    score += pin_conf * g_fusion_config.weight_pin;
    
    // 归一化权重总和
    float total_weight = g_fusion_config.weight_fingerprint +
                         g_fusion_config.weight_nfc +
                         g_fusion_config.weight_pin;
    
    if (total_weight > 0.0f) {
        score /= total_weight;
    }
    
    return score;
}

/**
 * @brief 根据融合得分判断决策
 * @param fusion_score 融合得分 (0.0-1.0)
 * @return 决策结果
 */
FusionDecision_t Config_MakeDecision(float fusion_score)
{
    if (fusion_score >= g_fusion_config.threshold_grant) {
        return DECISION_GRANT;
    }
    else if (fusion_score <= g_fusion_config.threshold_deny) {
        return DECISION_DENY;
    }
    else {
        return DECISION_NONE;
    }
}

/**
 * @brief 打印当前配置到缓冲区
 * @param buffer 输出缓冲区
 * @param buf_size 缓冲区大小
 */
void Config_PrintCurrent(char *buffer, int buf_size)
{
    if (buffer == NULL || buf_size <= 0) {
        return;
    }
    
    snprintf(buffer, buf_size,
        "========== 当前融合配置 ==========\r\n"
        "授权阈值: %.2f\r\n"
        "拒绝阈值: %.2f\r\n"
        "指纹权重: %.2f\r\n"
        "NFC权重: %.2f\r\n"
        "PIN权重: %.2f\r\n"
        "==================================\r\n",
        g_fusion_config.threshold_grant,
        g_fusion_config.threshold_deny,
        g_fusion_config.weight_fingerprint,
        g_fusion_config.weight_nfc,
        g_fusion_config.weight_pin
    );
}

