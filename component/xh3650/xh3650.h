#ifndef __XH3650_H__
#define __XH3650_H__

#include "stm32f4xx_hal.h"
#include <stdint.h>

/* ========== 功能开关（根据应用需求裁剪）========== */
#define XH3650_ENABLE_BLOCK_RW      0    // 0:禁用读写块功能（门禁不需要）
#define XH3650_ENABLE_WALLET        0    // 0:禁用电子钱包功能（门禁不需要）

/* ========== 返回码定义 ========== */
typedef enum {
    XH3650_OK = 0,              // 成功
    XH3650_ERROR = 1,           // 通用错误
    XH3650_TIMEOUT = 2,         // 超时
    XH3650_NO_CARD = 3,         // 无卡
    XH3650_READ_FAIL = 4,       // 读卡失败
    XH3650_WRITE_FAIL = 5,      // 写卡失败
    XH3650_CHECKSUM_ERROR = 6,  // 校验和错误
} XH3650_Status_t;

/* ========== 卡片类型定义 ========== */
typedef enum {
    CARD_TYPE_MIFARE_S50 = 0x0004,   // Mifare 1K (最常见)
    CARD_TYPE_MIFARE_S70 = 0x0002,   // Mifare 4K
    CARD_TYPE_UNKNOWN = 0xFFFF,
} CardType_t;

/* ========== 卡片信息结构体 ========== */
typedef struct {
    uint8_t uid[4];          // UID（4字节）
    CardType_t type;         // 卡片类型
} CardInfo_t;

/* ========== 配置参数 ========== */
#define XH3650_TIMEOUT_MS       100    // 串口超时时间（ms）- 降低超时避免阻塞
#define XH3650_MODULE_ADDR      0x30   // 模块默认地址
#define XH3650_BLOCK_SIZE       16     // 块大小（16字节）

/* ========== 核心功能（门禁必需）========== */

/**
 * @brief 初始化NFC模块（可选，仅打印日志）
 * @return 状态码
 */
XH3650_Status_t XH3650_Init(void);

/**
 * @brief 读取卡号（门禁核心功能）
 * @param card_info 卡片信息结构体指针
 * @param beep 是否蜂鸣（0:关闭, 1:开启）
 * @return 状态码
 */
XH3650_Status_t XH3650_ReadCardID(CardInfo_t *card_info, uint8_t beep);

/**
 * @brief 设置蜂鸣器
 * @param enable 0:关闭, 1:开启
 * @return 状态码
 */
XH3650_Status_t XH3650_SetBuzzer(uint8_t enable);

/**
 * @brief 打印卡片信息（调试用）
 * @param card_info 卡片信息指针
 */
void XH3650_PrintCardInfo(const CardInfo_t *card_info);

/* ========== 扩展功能（可选，门禁用不到）========== */

#if XH3650_ENABLE_BLOCK_RW
/**
 * @brief 读取指定块数据（适用场景：仓储管理、会员系统）
 * @param block 块号（0-63）
 * @param data 读取的数据缓冲区（至少16字节）
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_ReadBlock(uint8_t block, uint8_t *data, uint8_t beep);

/**
 * @brief 写入数据到指定块（适用场景：数据存储）
 * @param block 块号（0-63，避开块3）
 * @param data 要写入的数据（16字节）
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_WriteBlock(uint8_t block, const uint8_t *data, uint8_t beep);
#endif

#if XH3650_ENABLE_WALLET
/**
 * @brief 初始化电子钱包（适用场景：停车场、食堂、充电桩）
 * @param block 钱包块号
 * @param value 初始金额
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_WalletInit(uint8_t block, uint32_t value, uint8_t beep);

/**
 * @brief 充值（适用场景：充值系统）
 * @param block 钱包块号
 * @param value 充值金额
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_WalletCharge(uint8_t block, uint32_t value, uint8_t beep);

/**
 * @brief 扣款（适用场景：消费系统）
 * @param block 钱包块号
 * @param value 扣款金额
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_WalletDeduct(uint8_t block, uint32_t value, uint8_t beep);

/**
 * @brief 查询钱包余额（适用场景：余额查询）
 * @param block 钱包块号
 * @param balance 余额指针
 * @param beep 是否蜂鸣
 * @return 状态码
 */
XH3650_Status_t XH3650_WalletQuery(uint8_t block, uint32_t *balance, uint8_t beep);
#endif

#endif /* __XH3650_H__ */

