#ifndef __AS608_H
#define __AS608_H


#include "stm32f4xx_hal.h"
#include <stdint.h>
#include "mydefine.h"

/**
 * @file as608.h
 * @brief AS608/AS60x 指纹模块高层接口声明与常量定义
 * @details
 *  - 通信协议包格式：EF 01 + 设备地址(4B) + 包标识(1B) + 长度(2B: 载荷+2) + 载荷 + 校验(2B)
 *  - 校验和计算范围：包标识 + 长度高字节 + 长度低字节 + 载荷的所有字节
 *  - 本驱动上层接口基于命令包(0x01)与应答包(0x07)的典型交互流程进行封装
 */

/*==================== 指令码定义 ====================*/
/** 获取图像 */
#define PS_GET_IMG              0x01
/** 从图像生成特征 */
#define PS_GEN_CHAR             0x02
/** 两个特征比对 */
#define PS_MATCH                0x03
/** 在库中搜索 */
#define PS_SEARCH               0x04
/** 合并 CharBuffer1/2 生成模板 */
#define PS_REG_MODEL            0x05
/** 存储模板到 Flash */
#define PS_STORE_CHAR           0x06
/** 从 Flash 读取模板到 CharBuffer */
#define PS_LOAD_CHAR            0x07
/** 上传特征（不常用） */
#define PS_UP_CHAR              0x08
/** 下载特征（不常用） */
#define PS_DOWN_CHAR            0x09
/** 上传图像（大包，未在本驱动实现） */
#define PS_UP_IMG               0x0A
/** 下载图像（不常用） */
#define PS_DOWN_IMG             0x0B
/** 删除模板 */
#define PS_DELET_CHAR           0x0C
/** 清空指纹库 */
#define PS_EMPTY                0x0D
/** 写系统寄存器 */
#define PS_WRITE_REG            0x0E
/** 读系统参数 */
#define PS_READ_SYS_PARA        0x0F
/** 设置密码 */
#define PS_SET_PWD              0x12
/** 校验密码 */
#define PS_VFY_PWD              0x13
/** 获取随机数 */
#define PS_GET_RANDOM_CODE      0x14
/** 设置芯片地址 */
#define PS_SET_CHIP_ADDR        0x15
/** 读信息页 */
#define PS_READ_INFO_PAGE       0x16
/** 端口开关控制 */
#define PS_PORT_CTRL            0x17
/** 写便签 */
#define PS_WRITE_NOTEPAD        0x18
/** 读便签 */
#define PS_READ_NOTEPAD         0x19
/** 高速搜索 */
#define PS_HIGH_SPEED_SEARCH    0x1B
/** 有效模板数量 */
#define PS_VALID_TMPL_NUM       0x1D

/*==================== 应答码定义 ====================*/
/** 指令执行成功/OK */
#define PS_OK                   0x00
/** 数据包接收错误 */
#define PS_PACK_REC_ERR         0x01
/** 未检测到手指 */
#define PS_NO_FINGER            0x02
/** 录制图像失败 */
#define PS_GET_IMG_FAIL         0x03
/** 图像过干 */
#define PS_IMG_TOO_DRY          0x04
/** 图像过湿 */
#define PS_IMG_TOO_WET          0x05
/** 图像太乱 */
#define PS_IMG_MESSY            0x06
/** 特征点过少 */
#define PS_FEAT_TOO_FEW         0x07
/** 比对失败 */
#define PS_MATCH_FAIL           0x08
/** 搜索失败（无匹配） */
#define PS_SEARCH_FAIL          0x09
/** 合成模板失败 */
#define PS_MERGE_FAIL           0x0A
/** 地址越界 */
#define PS_ADDR_OVER_RANGE      0x0B
/** 读模板错误 */
#define PS_READ_TMPL_ERR        0x0C
/** 上传特征失败 */
#define PS_UP_CHAR_FAIL         0x0D
/** 无法接收后续数据包 */
#define PS_CANT_REC_FOLLOW_PACK 0x0E
/** 上传图像失败 */
#define PS_UP_IMG_FAIL          0x0F
/** 删除模板失败 */
#define PS_DELET_TMPL_FAIL      0x10
/** 清空指纹库失败 */
#define PS_EMPTY_DB_FAIL        0x11
/** 密码不正确 */
#define PS_PWD_INCORRECT        0x13
/** 缓冲区无有效图像 */
#define PS_NO_VALID_IMG_IN_BUF  0x15
/** 写入 FLASH 错误 */
#define PS_WRITE_FLASH_ERR      0x18
/** 指纹库已满 */
#define PS_DB_FULL              0x1F

/*==================== 缓冲区编号 ====================*/
/** 特征缓冲区1 */
#define CHAR_BUFFER1            0x01
/** 特征缓冲区2 */
#define CHAR_BUFFER2            0x02

/**
 * @brief AS60x 返回状态码
 */
typedef enum {
    AS60X_OK = 0,       /**< 成功 */
    AS60X_ERROR,        /**< 失败或应答码非 0 且未细分 */
    AS60X_TIMEOUT,      /**< 通信超时 */
    AS60X_NO_FINGER,    /**< 未检测到手指（从应答码映射） */
    AS60X_MATCH_FAIL,   /**< 比对/搜索失败（从应答码映射） */
    AS60X_DB_FULL,      /**< 指纹库满（从应答码映射） */
} AS60x_Status;

/**
 * @brief 系统参数
 */
typedef struct {
    uint16_t status_reg;     /**< 状态寄存器 */
    uint16_t sensor_type;    /**< 传感器类型 */
    uint16_t db_size;        /**< 指纹库容量 */
    uint16_t security_level; /**< 安全等级 */
    uint32_t device_addr;    /**< 设备通信地址 */
    uint16_t packet_size;    /**< 包长配置（如 32/64/128/256） */
    uint16_t baud_rate;      /**< 波特率配置（编码值） */
} AS60x_SysPara;

/**
 * @brief 初始化 AS60x 模块，保存 UART 句柄
 * @param huart HAL UART 句柄
 */
void AS60x_Init(UART_HandleTypeDef* huart);

/**
 * @brief 检查模块连接（通过读取系统参数）
 * @return AS60X_OK 表示连接正常并能够通信
 */
AS60x_Status AS60x_CheckConnection(void);

/**
 * @brief 采集指纹图像
 * @return
 *  - AS60X_OK：采集成功
 *  - AS60X_NO_FINGER：未检测到手指
 *  - 其他错误码：采集失败
 */
AS60x_Status AS60x_GetImage(void);

/**
 * @brief 从图像生成特征，写入缓冲区
 * @param buffer_id CHAR_BUFFER1 或 CHAR_BUFFER2
 * @return AS60X_OK 表示生成成功
 */
AS60x_Status AS60x_GenChar(uint8_t buffer_id);

/**
 * @brief 在指纹库中搜索
 * @param buffer_id 特征缓冲区（通常为 CHAR_BUFFER1）
 * @param start_page 起始页（模板起始 ID）
 * @param page_num 搜索页数量
 * @param page_id 输出：匹配到的模板 ID
 * @param score 输出：匹配评分
 * @return AS60X_OK 表示找到匹配；AS60X_MATCH_FAIL 表示未匹配
 */
AS60x_Status AS60x_Search(uint8_t buffer_id, uint16_t start_page, uint16_t page_num, uint16_t* page_id, uint16_t* score);

/**
 * @brief 合并 CharBuffer1/2 生成模板
 * @return AS60X_OK 表示合成成功
 */
AS60x_Status AS60x_RegModel(void);

/**
 * @brief 存储模板到指纹库
 * @param buffer_id 源缓冲区（通常为 CHAR_BUFFER1）
 * @param page_id 目标模板 ID
 * @return AS60X_OK 表示存储成功；AS60X_DB_FULL 指纹库已满
 */
AS60x_Status AS60x_StoreChar(uint8_t buffer_id, uint16_t page_id);

/**
 * @brief 清空指纹库
 * @return AS60X_OK 表示清空成功
 */
AS60x_Status AS60x_EmptyDatabase(void);

/**
 * @brief 读取系统参数
 * @param sys_para 输出：系统参数结构体
 * @return AS60X_OK 表示读取成功且数据有效
 */
AS60x_Status AS60x_ReadSysPara(AS60x_SysPara* sys_para);

/**
 * @brief 自动录入指纹（封装 GetImage/GenChar/RegModel/StoreChar）
 * @param page_id 目标模板 ID
 * @return AS60X_OK 表示录入成功
 */
AS60x_Status AS60x_EnrollFingerprint(uint16_t page_id);

/**
 * @brief 自动验证指纹（封装 GetImage/GenChar/Search）
 * @param page_id 输出：匹配模板 ID
 * @param score 输出：匹配评分
 * @return AS60X_OK 表示匹配成功；AS60X_MATCH_FAIL 表示未匹配
 */
AS60x_Status AS60x_VerifyFingerprint(uint16_t* page_id, uint16_t* score);

/**
 * @brief 设置验证中断标志（允许用户取消正在进行的验证）
 */
void AS60x_CancelVerify(void);

/**
 * @brief 清除验证中断标志
 */
void AS60x_ClearCancelFlag(void);

/**
 * @brief 获取有效指纹模板数量
 * @param count 输出：有效模板数量
 * @return AS60X_OK 表示成功获取
 */
AS60x_Status AS60x_GetValidTmplNum(uint16_t* count);

/**
 * @brief 删除指定范围的指纹模板
 * @param page_id 起始页码（ID）
 * @param num 删除数量（删除page_id到page_id+num-1的模板）
 * @return AS60X_OK 表示删除成功
 */
AS60x_Status AS60x_DeleteChar(uint16_t page_id, uint16_t num);

#ifdef __cplusplus
}
#endif

#endif /* __AS608_H */

