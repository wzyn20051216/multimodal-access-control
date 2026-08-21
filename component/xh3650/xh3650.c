#include "xh3650.h"
#include "usart_app.h"
#include "usart.h"
#include <string.h>

/* ========== 私有函数声明 ========== */
static uint8_t calculate_checksum(const uint8_t *data, uint8_t len);
static XH3650_Status_t receive_response(uint8_t *resp, uint8_t *resp_len, uint16_t timeout);

/* ========== 校验和计算（异或取反）========== */
static uint8_t calculate_checksum(const uint8_t *data, uint8_t len)
{
    uint8_t checksum = 0;
    for (uint8_t i = 0; i < len; i++) {
        checksum ^= data[i];
    }
    return ~checksum;  // 取反
}

/* ========== 从环形缓冲区接收响应 ========== */
static XH3650_Status_t receive_response(uint8_t *resp, uint8_t *resp_len, uint16_t timeout)
{
    uint32_t start_time = HAL_GetTick();
    uint8_t header[2] = {0};
    uint8_t pkg_len = 0;
    
    /* 1. 等待至少2字节（包头）*/
    while (uart3_available() < 2) {
        if (HAL_GetTick() - start_time > timeout) {
            return XH3650_TIMEOUT;
        }
        HAL_Delay(1);
    }
    
    /* 2. 读取包头 */
    uart3_get_data(header, 2);
    pkg_len = header[1];
    
    if (pkg_len < 2 || pkg_len > 64) {
        my_printf(&huart1, "[XH3650] Invalid pkg length: %u\r\n", pkg_len);
        return XH3650_ERROR;
    }
    
    /* 3. 等待剩余数据 */
    while (uart3_available() < (pkg_len - 2)) {
        if (HAL_GetTick() - start_time > timeout) {
            my_printf(&huart1, "[XH3650] RX timeout\r\n");
            return XH3650_TIMEOUT;
        }
        HAL_Delay(1);
    }
    
    /* 4. 读取完整包 */
    resp[0] = header[0];
    resp[1] = header[1];
    uart3_get_data(&resp[2], pkg_len - 2);
    
    *resp_len = pkg_len;
    
    /* 5. 校验和验证 */
    uint8_t calc_checksum = calculate_checksum(resp, pkg_len - 1);
    if (calc_checksum != resp[pkg_len - 1]) {
        my_printf(&huart1, "[XH3650] Checksum error: expect 0x%02X, got 0x%02X\r\n", 
                  calc_checksum, resp[pkg_len - 1]);
        return XH3650_CHECKSUM_ERROR;
    }
    
    /* 6. 检查状态码 */
    if (pkg_len >= 5 && resp[4] != 0x00) {
        my_printf(&huart1, "[XH3650] Operation failed, status: 0x%02X\r\n", resp[4]);
        return XH3650_ERROR;
    }
    
    return XH3650_OK;
}

/* ========== 初始化（可选，仅打印日志）========== */
XH3650_Status_t XH3650_Init(void)
{
    my_printf(&huart1, "[XH3650] NFC init done (UART3, 115200bps)\r\n");
    return XH3650_OK;
}

/* ========== 读取卡号（门禁核心功能）========== */
XH3650_Status_t XH3650_ReadCardID(CardInfo_t *card_info, uint8_t beep)
{
    if (card_info == NULL) {
        return XH3650_ERROR;
    }
    
    /* 构造命令：0x02 0x08 0xB0 0x30 0x00 蜂鸣状态 0x00 校验和 */
    uint8_t cmd[8] = {
        0x02,
        0x08,
        0xB0,
        XH3650_MODULE_ADDR,
        0x00,
        beep ? 0x01 : 0x00,
        0x00,
        0x00
    };
    cmd[7] = calculate_checksum(cmd, 7);
    
    /* 清空环形缓冲区（避免旧数据干扰）*/
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    
    /* 发送命令 */
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[20] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_TIMEOUT) {
        return XH3650_NO_CARD;  // 超时表示无卡
    }
    
    if (status != XH3650_OK) {
        return status;
    }
    
    /* 解析响应：0x02 0x0C 0xB0 0x30 0x00 卡类型（2字节） 卡号（4字节） 校验和 */
    if (resp_len < 12) {
        my_printf(&huart1, "[XH3650] Response too short: %u\r\n", resp_len);
        return XH3650_ERROR;
    }
    
    /* 提取卡类型（大端序）*/
    card_info->type = (CardType_t)((resp[5] << 8) | resp[6]);
    
    /* 提取UID（4字节）*/
    memcpy(card_info->uid, &resp[7], 4);
    
    my_printf(&huart1, "[XH3650] Read OK, UID: %02X %02X %02X %02X\r\n",
              card_info->uid[0], card_info->uid[1], 
              card_info->uid[2], card_info->uid[3]);
    
    return XH3650_OK;
}

/* ========== 设置蜂鸣器 ========== */
XH3650_Status_t XH3650_SetBuzzer(uint8_t enable)
{
    /* 命令格式：0x01 0x08 0xA2 0x30 0x00（关闭）/0x01（开启） 0x00 0x00 校验和 */
    uint8_t cmd[8] = {
        0x01,
        0x08,
        0xA2,
        XH3650_MODULE_ADDR,
        enable ? 0x01 : 0x00,
        0x00,
        0x00,
        0x00
    };
    cmd[7] = calculate_checksum(cmd, 7);
    
    /* 清空缓冲区 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    
    /* 发送命令 */
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_OK) {
        my_printf(&huart1, "[XH3650] Buzzer: %s\r\n", enable ? "ON" : "OFF");
    }
    
    return status;
}

/* ========== 打印卡片信息 ========== */
void XH3650_PrintCardInfo(const CardInfo_t *card_info)
{
    if (card_info == NULL) {
        return;
    }
    
    my_printf(&huart1, "[XH3650] Card type: 0x%04X ", card_info->type);
    if (card_info->type == CARD_TYPE_MIFARE_S50) {
        my_printf(&huart1, "(Mifare 1K)\r\n");
    } else if (card_info->type == CARD_TYPE_MIFARE_S70) {
        my_printf(&huart1, "(Mifare 4K)\r\n");
    } else {
        my_printf(&huart1, "(Unknown)\r\n");
    }
    
    my_printf(&huart1, "[XH3650] UID: %02X %02X %02X %02X\r\n",
              card_info->uid[0], card_info->uid[1], 
              card_info->uid[2], card_info->uid[3]);
}

/* ========== 以下为扩展功能，门禁用不到，但保留代码方便移植 ========== */

#if XH3650_ENABLE_BLOCK_RW
/**
 * @brief 读写块功能（适用场景：会员卡、仓储管理）
 * @note 门禁系统可禁用此功能，仅验证UID即可
 */
XH3650_Status_t XH3650_ReadBlock(uint8_t block, uint8_t *data, uint8_t beep)
{
    if (data == NULL || block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x08 0xB1 0x30 块号 蜂鸣状态 0x00 校验和 */
    uint8_t cmd[8] = {
        0x02, 0x08, 0xB1, XH3650_MODULE_ADDR,
        block, beep ? 0x01 : 0x00, 0x00, 0x00
    };
    cmd[7] = calculate_checksum(cmd, 7);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[32] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status != XH3650_OK) {
        my_printf(&huart1, "[XH3650] 读块%u失败\r\n", block);
        return status;
    }
    
    /* 解析数据：0x02 0x16 0xB1 0x30 0x00 16字节数据 校验和 */
    if (resp_len < 22) {
        my_printf(&huart1, "[XH3650] 响应数据不足\r\n");
        return XH3650_ERROR;
    }
    
    memcpy(data, &resp[5], XH3650_BLOCK_SIZE);
    my_printf(&huart1, "[XH3650] 读块%u成功\r\n", block);
    
    return XH3650_OK;
}

XH3650_Status_t XH3650_WriteBlock(uint8_t block, const uint8_t *data, uint8_t beep)
{
    if (data == NULL || block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x17 0xB2 0x30 块号 蜂鸣状态 16字节数据 校验和 */
    uint8_t cmd[24] = {
        0x02, 0x17, 0xB2, XH3650_MODULE_ADDR, block, beep ? 0x01 : 0x00
    };
    memcpy(&cmd[6], data, XH3650_BLOCK_SIZE);
    cmd[23] = calculate_checksum(cmd, 23);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_OK) {
        my_printf(&huart1, "[XH3650] 写块%u成功\r\n", block);
    } else {
        my_printf(&huart1, "[XH3650] 写块%u失败\r\n", block);
    }
    
    return status;
}
#endif /* XH3650_ENABLE_BLOCK_RW */

#if XH3650_ENABLE_WALLET
/**
 * ========== 电子钱包功能（门禁用不到，保留供以后移植）==========
 * 
 * 适用场景：
 *   - 停车场收费系统
 *   - 食堂消费系统
 *   - 充电桩计费系统
 *   - 储值卡应用
 * 
 * 使用方法：
 *   1. 在 xh3650.h 中设置 XH3650_ENABLE_WALLET 为 1
 *   2. 参考下方代码示例进行调用
 * 
 * 示例代码：
 *   // 初始化钱包（块8，初始余额100元）
 *   XH3650_WalletInit(8, 10000, 1);  // 金额单位：分
 *   
 *   // 查询余额
 *   uint32_t balance;
 *   XH3650_WalletQuery(8, &balance, 0);
 *   my_printf(&huart1, "当前余额: %.2f元\n", balance / 100.0);
 *   
 *   // 扣费50元
 *   XH3650_WalletDeduct(8, 5000, 1);
 */
XH3650_Status_t XH3650_WalletInit(uint8_t block, uint32_t value, uint8_t beep)
{
    if (block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x0B 0xB4 0x30 块号 蜂鸣状态 4字节初始值（低位到高位） 校验和 */
    uint8_t cmd[12] = {
        0x02, 0x0B, 0xB4, XH3650_MODULE_ADDR, block, beep ? 0x01 : 0x00,
        (uint8_t)(value & 0xFF),
        (uint8_t)((value >> 8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF),
        (uint8_t)((value >> 24) & 0xFF),
        0x00, 0x00
    };
    cmd[11] = calculate_checksum(cmd, 11);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_OK) {
        my_printf(&huart1, "[XH3650] 钱包初始化成功，块%u，初始值: %u\r\n", block, (unsigned int)value);
    } else {
        my_printf(&huart1, "[XH3650] 钱包初始化失败\r\n");
    }
    
    return status;
}

XH3650_Status_t XH3650_WalletCharge(uint8_t block, uint32_t value, uint8_t beep)
{
    if (block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x0B 0xB6 0x30 块号 蜂鸣状态 4字节加值 校验和 */
    uint8_t cmd[12] = {
        0x02, 0x0B, 0xB6, XH3650_MODULE_ADDR, block, beep ? 0x01 : 0x00,
        (uint8_t)(value & 0xFF),
        (uint8_t)((value >> 8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF),
        (uint8_t)((value >> 24) & 0xFF),
        0x00, 0x00
    };
    cmd[11] = calculate_checksum(cmd, 11);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_OK) {
        my_printf(&huart1, "[XH3650] 充值成功: +%u\r\n", (unsigned int)value);
    } else {
        my_printf(&huart1, "[XH3650] 充值失败\r\n");
    }
    
    return status;
}

XH3650_Status_t XH3650_WalletDeduct(uint8_t block, uint32_t value, uint8_t beep)
{
    if (block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x0B 0xB5 0x30 块号 蜂鸣状态 4字节减值 校验和 */
    uint8_t cmd[12] = {
        0x02, 0x0B, 0xB5, XH3650_MODULE_ADDR, block, beep ? 0x01 : 0x00,
        (uint8_t)(value & 0xFF),
        (uint8_t)((value >> 8) & 0xFF),
        (uint8_t)((value >> 16) & 0xFF),
        (uint8_t)((value >> 24) & 0xFF),
        0x00, 0x00
    };
    cmd[11] = calculate_checksum(cmd, 11);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status == XH3650_OK) {
        my_printf(&huart1, "[XH3650] 扣款成功: -%u\r\n", (unsigned int)value);
    } else {
        my_printf(&huart1, "[XH3650] 扣款失败\r\n");
    }
    
    return status;
}

XH3650_Status_t XH3650_WalletQuery(uint8_t block, uint32_t *balance, uint8_t beep)
{
    if (balance == NULL || block > 63) {
        return XH3650_ERROR;
    }
    
    /* 命令格式：0x02 0x08 0xB7 0x30 块号 蜂鸣状态 0x00 校验和 */
    uint8_t cmd[8] = {
        0x02, 0x08, 0xB7, XH3650_MODULE_ADDR,
        block, beep ? 0x01 : 0x00, 0x00, 0x00
    };
    cmd[7] = calculate_checksum(cmd, 7);
    
    /* 清空缓冲区并发送 */
    uint8_t dummy[128];
    while (uart3_available() > 0) {
        uart3_get_data(dummy, uart3_available());
    }
    uart3_send_data(cmd, sizeof(cmd));
    
    /* 接收响应 */
    uint8_t resp[16] = {0};
    uint8_t resp_len = 0;
    
    XH3650_Status_t status = receive_response(resp, &resp_len, XH3650_TIMEOUT_MS);
    
    if (status != XH3650_OK) {
        my_printf(&huart1, "[XH3650] 查询余额失败\r\n");
        return status;
    }
    
    /* 解析响应：0x02 0x0A 0xB7 0x30 0x00 4字节余额（低位到高位） 校验和 */
    if (resp_len < 10) {
        my_printf(&huart1, "[XH3650] 余额数据不足\r\n");
        return XH3650_ERROR;
    }
    
    /* 提取余额（小端序）*/
    *balance = resp[5] | (resp[6] << 8) | (resp[7] << 16) | (resp[8] << 24);
    
    my_printf(&huart1, "[XH3650] 当前余额: %u\r\n", (unsigned int)*balance);
    
    return XH3650_OK;
}
#endif /* XH3650_ENABLE_WALLET */

