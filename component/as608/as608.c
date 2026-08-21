#include "as608.h"
#include "usart_app.h"
#include <string.h>
#include <stdio.h>

/* ========== 调试开关与工具 ========== */
#ifndef AS60X_DEBUG
#define AS60X_DEBUG 1
#endif

#if AS60X_DEBUG
/**
 * @brief 调试打印：以十六进制输出数据包内容到串口1
 * @param tag 标签，如 "TX" 或 "RX"
 * @param data 数据指针
 * @param len 数据长度
 */
static void AS60x_DumpHex(const char* tag, const uint8_t* data, uint16_t len) {
    my_printf(&huart1, "[AS60X][%s] len=%u", tag, (unsigned)len);
    /* 每行输出最多16B，避免过长 */
    for (uint16_t i = 0; i < len; i += 16) {
        char line[16 * 3 + 1];
        uint16_t n = (len - i) > 16 ? 16 : (len - i);
        for (uint16_t j = 0; j < n; j++) {
            sprintf(&line[j * 3], "%02X ", data[i + j]);
        }
        line[n * 3] = '\0';
        my_printf(&huart1, "  %s", line);
    }
}
#endif

/* 固定包头 */
static const uint8_t AS60X_PACKET_HEADER[2] = {0xEF, 0x01};
/* 缺省设备地址（可通过 ReadSysPara 获取真实地址后覆盖） */
static uint32_t as60x_address = 0xFFFFFFFF;
/* 保存 HAL UART 句柄（当前适配未直接使用，uart_send_data/uart_get_data 为固定串口） */
static UART_HandleTypeDef* as60x_huart = NULL;

/* 验证中断标志（用于允许用户按返回键取消验证） */
static volatile uint8_t s_verify_cancel_flag = 0;

/* 内部函数声明 */
static void AS60x_SendPacket(uint8_t packet_type, const uint8_t* payload, uint16_t length);
static AS60x_Status AS60x_ReceivePacket(uint8_t* buffer, uint16_t* length, uint32_t timeout);

/**
 * @brief 初始化 AS60x 模块，保存 UART 句柄
 * @param huart HAL UART 句柄
 */
void AS60x_Init(UART_HandleTypeDef* huart) {
    as60x_huart = huart;
    (void)as60x_huart; // 当前未直接使用
}

/**
 * @brief 发送一帧 AS60x 协议包
 * @param packet_type 包类型（0x01: Command, 0x02: Data, 0x07: Ack 等）
 * @param payload 载荷（命令包首字节为指令码）
 * @param length 载荷长度
 * @note 长度字段为 payload_len + 2（尾部校验两个字节），checksum = packet_type + lenH + lenL + sum(payload)
 */
static void AS60x_SendPacket(uint8_t packet_type, const uint8_t* payload, uint16_t length) {
    /* 计算长度字段（载荷 + 2 字节校验） */
    uint16_t len_field = (uint16_t)(length + 2);

    /* 典型命令包很短，预留足够空间 */
    uint8_t tx_buffer[64 + 256];
    uint16_t checksum = 0;
    uint16_t index = 0;

    /* 包头 */
    memcpy(&tx_buffer[index], AS60X_PACKET_HEADER, 2);
    index += 2;

    /* 地址（高到低） */
    tx_buffer[index++] = (uint8_t)((as60x_address >> 24) & 0xFF);
    tx_buffer[index++] = (uint8_t)((as60x_address >> 16) & 0xFF);
    tx_buffer[index++] = (uint8_t)((as60x_address >> 8) & 0xFF);
    tx_buffer[index++] = (uint8_t)(as60x_address & 0xFF);

    /* 包类型 */
    tx_buffer[index] = packet_type;
    checksum += tx_buffer[index];
    index++;

    /* 长度（高字节在前），并计入校验 */
    tx_buffer[index] = (uint8_t)((len_field >> 8) & 0xFF);
    checksum += tx_buffer[index];
    index++;
    tx_buffer[index] = (uint8_t)(len_field & 0xFF);
    checksum += tx_buffer[index];
    index++;

    /* 载荷并计入校验 */
    for (uint16_t i = 0; i < length; i++) {
        tx_buffer[index] = payload[i];
        checksum += tx_buffer[index];
        index++;
    }

    /* 校验和（高字节在前） */
    tx_buffer[index++] = (uint8_t)((checksum >> 8) & 0xFF);
    tx_buffer[index++] = (uint8_t)(checksum & 0xFF);

    /* 调试输出发送包 */
#if AS60X_DEBUG
    AS60x_DumpHex("TX", tx_buffer, index);
#endif
    /* 通过应用层 UART 发送 */
    uart_send_data(tx_buffer, index);
}

/**
 * @brief 接收一帧 AS60x 协议包（基本状态机 + 校验）
 * @param buffer 输出：接收缓冲（容纳完整包）
 * @param length 输出：完整包总长度（含头/地址/类型/长度/载荷/校验）
 * @param timeout 超时 ms
 * @return AS60X_OK 成功；AS60X_TIMEOUT 超时；AS60X_ERROR 校验失败
 */
static AS60x_Status AS60x_ReceivePacket(uint8_t* buffer, uint16_t* length, uint32_t timeout) {
    uint32_t start_tick = HAL_GetTick();
    uint16_t index = 0;
    uint16_t len_field = 0;
    const uint16_t MAX_LEN_FIELD = 512;

    while ((HAL_GetTick() - start_tick) < timeout) {
        if (uart_get_data(&buffer[index], 1) == 1) {
            switch (index) {
                case 0: // 0xEF
                    if (buffer[0] != 0xEF) { index = 0; continue; }
                    index++;
                    break;
                case 1: // 0x01
                    if (buffer[1] != 0x01) { index = 0; continue; }
                    index++;
                    break;
                case 2: case 3: case 4: case 5: // 地址 4B
                    index++;
                    break;
                case 6: // 包类型
                    index++;
                    break;
                case 7: // 长度高
                    len_field = ((uint16_t)buffer[7]) << 8;
                    index++;
                    break;
                case 8: // 长度低
                    len_field |= buffer[8];
                    if (len_field == 0 || len_field > MAX_LEN_FIELD) {
                        index = 0;
                        len_field = 0;
                        continue;
                    }
                    index++;
                    break;
                default:
                    index++;
                    break;
            }

            /* 期望总长 = 2(头) + 4(地址) + 1(类型) + 2(长度) + len_field */
            uint16_t expected_total = (uint16_t)(2 + 4 + 1 + 2 + len_field);
            if (len_field != 0 && index == expected_total) {
                /* 计算并校验 checksum：type + lenH + lenL + payload */
                uint16_t calc_sum = 0;
                calc_sum += buffer[6];
                calc_sum += buffer[7];
                calc_sum += buffer[8];
                uint16_t payload_len = (uint16_t)(len_field - 2);
                for (uint16_t i = 0; i < payload_len; i++) {
                    calc_sum += buffer[9 + i];
                }
                uint16_t recv_sum = ((uint16_t)buffer[9 + payload_len] << 8) | buffer[10 + payload_len];
                if (calc_sum != recv_sum) {
#if AS60X_DEBUG
                    AS60x_DumpHex("RX(CKSUM_ERR)", buffer, expected_total);
#endif
                    return AS60X_ERROR;
                }

#if AS60X_DEBUG
                AS60x_DumpHex("RX", buffer, expected_total);
#endif
                *length = index;
                return AS60X_OK;
            }
        }
    }
    return AS60X_TIMEOUT;
}

/**
 * @brief 检查模块连通性（通过读取系统参数）
 * @return AS60X_OK 成功；否则返回错误码
 */
AS60x_Status AS60x_CheckConnection(void) {
    AS60x_SysPara para;
    return AS60x_ReadSysPara(&para);
}

/**
 * @brief 采集指纹图像
 * @return AS60X_OK 成功；AS60X_NO_FINGER 无手指；其他为错误
 */
AS60x_Status AS60x_GetImage(void) {
    uint8_t cmd = PS_GET_IMG;
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, &cmd, 1);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 5000); // 等待按压可适当拉长

    if (status != AS60X_OK) return status;

    if (rx_buffer[9] == PS_OK) return AS60X_OK;
    if (rx_buffer[9] == PS_NO_FINGER) return AS60X_NO_FINGER;

    return AS60X_ERROR;
}

/**
 * @brief 将图像生成为特征文件
 * @param buffer_id 目标特征缓冲区（CHAR_BUFFER1 或 CHAR_BUFFER2）
 * @return AS60X_OK 成功，否则为错误
 */
AS60x_Status AS60x_GenChar(uint8_t buffer_id) {
    uint8_t payload[2] = {PS_GEN_CHAR, buffer_id};
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, payload, 2);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 1000);

    if (status != AS60X_OK) return status;
    if (rx_buffer[9] == PS_OK) return AS60X_OK;

    return AS60X_ERROR;
}

/**
 * @brief 在指纹库中搜索
 * @param buffer_id 待比对的特征缓冲区
 * @param start_page 起始页
 * @param page_num 检索页数
 * @param page_id 输出：匹配到的模板 ID
 * @param score 输出：匹配分数
 * @return AS60X_OK 匹配成功；AS60X_MATCH_FAIL 未匹配；其他错误
 */
AS60x_Status AS60x_Search(uint8_t buffer_id, uint16_t start_page, uint16_t page_num, uint16_t* page_id, uint16_t* score) {
    uint8_t payload[6] = {
        PS_SEARCH,
        buffer_id,
        (uint8_t)(start_page >> 8),
        (uint8_t)start_page,
        (uint8_t)(page_num >> 8),
        (uint8_t)page_num
    };
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, payload, 6);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 1000);

    if (status != AS60X_OK) return status;

    if (rx_buffer[9] == PS_OK) {
        *page_id = (uint16_t)((rx_buffer[10] << 8) | rx_buffer[11]);
        *score   = (uint16_t)((rx_buffer[12] << 8) | rx_buffer[13]);
        return AS60X_OK;
    }
    if (rx_buffer[9] == PS_SEARCH_FAIL) return AS60X_MATCH_FAIL;

    return AS60X_ERROR;
}

/**
 * @brief 合并两次特征生成模板
 * @return AS60X_OK 成功，否则为错误
 */
AS60x_Status AS60x_RegModel(void) {
    uint8_t cmd = PS_REG_MODEL;
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, &cmd, 1);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 1000);

    if (status != AS60X_OK) return status;
    if (rx_buffer[9] == PS_OK) return AS60X_OK;

    return AS60X_ERROR;
}

/**
 * @brief 存储模板
 * @param buffer_id 来源特征缓冲区
 * @param page_id 目标模板 ID
 * @return AS60X_OK 成功；AS60X_DB_FULL 库满；其他错误
 */
AS60x_Status AS60x_StoreChar(uint8_t buffer_id, uint16_t page_id) {
    uint8_t payload[4] = {
        PS_STORE_CHAR,
        buffer_id,
        (uint8_t)(page_id >> 8),
        (uint8_t)page_id
    };
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, payload, 4);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 3000);  /* FreeRTOS: 增加到 3秒 */

    if (status != AS60X_OK) return status;
    if (rx_buffer[9] == PS_OK) return AS60X_OK;
    if (rx_buffer[9] == PS_DB_FULL) return AS60X_DB_FULL;

    return AS60X_ERROR;
}

/**
 * @brief 清空指纹库
 * @return AS60X_OK 成功，否则为错误
 */
AS60x_Status AS60x_EmptyDatabase(void) {
    uint8_t cmd = PS_EMPTY;
    uint8_t rx_buffer[32];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, &cmd, 1);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 1000);

    if (status != AS60X_OK) return status;
    if (rx_buffer[9] == PS_OK) return AS60X_OK;

    return AS60X_ERROR;
}

/**
 * @brief 读取系统参数
 * @param sys_para 输出：系统参数
 * @return AS60X_OK 成功，否则为错误
 */
AS60x_Status AS60x_ReadSysPara(AS60x_SysPara* sys_para) {
    uint8_t cmd = PS_READ_SYS_PARA;
    uint8_t rx_buffer[64];
    uint16_t rx_len;
    AS60x_Status status;

    AS60x_SendPacket(0x01, &cmd, 1);
    status = AS60x_ReceivePacket(rx_buffer, &rx_len, 1000);

    if (status != AS60X_OK) return status;

    if (rx_buffer[9] == PS_OK && rx_len >= 28) {
        int p = 10;
        sys_para->status_reg     = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]); p+=2;
        sys_para->sensor_type    = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]); p+=2;
        sys_para->db_size        = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]); p+=2;
        sys_para->security_level = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]); p+=2;
        sys_para->device_addr    = ((uint32_t)rx_buffer[p] << 24) | ((uint32_t)rx_buffer[p+1] << 16) |
                                   ((uint32_t)rx_buffer[p+2] << 8) | (uint32_t)rx_buffer[p+3]; p+=4;
        sys_para->packet_size    = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]); p+=2;
        sys_para->baud_rate      = (uint16_t)((rx_buffer[p] << 8) | rx_buffer[p+1]);
        return AS60X_OK;
    }
    return AS60X_ERROR;
}

/**
 * @brief 自动录入指纹（GetImage - GenChar1 - GetImage - GenChar2 - RegModel - StoreChar）
 * @param page_id 目标模板 ID
 * @return AS60X_OK 成功，否则返回错误码
 */
AS60x_Status AS60x_EnrollFingerprint(uint16_t page_id) {
    AS60x_Status status;

    my_printf(&huart1, "请按下手指进行第一次录入...\r\n");
    while (AS60x_GetImage() == AS60X_NO_FINGER);

    status = AS60x_GenChar(CHAR_BUFFER1);
    if (status != AS60X_OK) {
        my_printf(&huart1, "第一次特征生成失败!\r\n");
        return status;
    }
    my_printf(&huart1, "第一次成功，请抬起手指...\r\n");
    HAL_Delay(2000);

    my_printf(&huart1, "请再次按下同一手指进行第二次录入...\r\n");
    while (AS60x_GetImage() == AS60X_NO_FINGER);

    status = AS60x_GenChar(CHAR_BUFFER2);
    if (status != AS60X_OK) {
        my_printf(&huart1, "第二次特征生成失败!\r\n");
        return status;
    }

    my_printf(&huart1, "正在合并模板...\r\n");
    status = AS60x_RegModel();
    if (status != AS60X_OK) {
        my_printf(&huart1, "合并失败，可能两次指纹不一致!\r\n");
        return status;
    }

    my_printf(&huart1, "存储模板到 ID: %d...\r\n", page_id);
    status = AS60x_StoreChar(CHAR_BUFFER1, page_id);
    if (status != AS60X_OK) {
        my_printf(&huart1, "存储失败!\r\n");
        return status;
    }

    my_printf(&huart1, "录入成功!\r\n");
    return AS60X_OK;
}

/**
 * @brief 设置验证中断标志（允许用户取消正在进行的验证）
 */
void AS60x_CancelVerify(void) {
    s_verify_cancel_flag = 1;
}

/**
 * @brief 清除验证中断标志
 */
void AS60x_ClearCancelFlag(void) {
    s_verify_cancel_flag = 0;
}

/**
 * @brief 自动验证指纹（GetImage - GenChar - Search）
 * @param page_id 输出：匹配到的模板 ID
 * @param score 输出：匹配分数
 * @return AS60X_OK 成功匹配；AS60X_MATCH_FAIL 未匹配；其他错误
 * @note 支持通过 AS60x_CancelVerify() 中断验证过程
 */
AS60x_Status AS60x_VerifyFingerprint(uint16_t* page_id, uint16_t* score) {
    AS60x_Status status;
    uint32_t timeout = HAL_GetTick() + 3000;  /* 3秒超时 */
    uint8_t first_try = 1;

    /* 清除中断标志（开始新的验证） */
    s_verify_cancel_flag = 0;
    
    /* 循环检测直到检测到手指或超时 */
    uint8_t retry_count = 0;
    while (HAL_GetTick() < timeout) {
        /* 检查用户是否取消验证 */
        if (s_verify_cancel_flag) {
            my_printf(&huart1, "[INFO] Verification cancelled by user\r\n");
            return AS60X_NO_FINGER;  /* 返回未检测到手指，表示取消 */
        }
        
        status = AS60x_GetImage();
        retry_count++;
        
        if (status == AS60X_OK) {
            /* 检测到手指，跳出循环继续验证 */
            my_printf(&huart1, "检测到手指，请保持按压...\r\n");
            break;
        }
        else if (status == AS60X_NO_FINGER) {
            /* 未检测到手指，继续等待 */
            if (first_try) {
                my_printf(&huart1, "Please press finger (will retry for 3 sec)...\r\n");
                first_try = 0;
            }
            HAL_Delay(100);  /* 延时100ms后重试 */
            continue;
        }
        else {
            /* 其他错误，直接返回 */
            my_printf(&huart1, "[ERROR] GetImage failed: 0x%02X\r\n", status);
            return status;
        }
    }
    
    /* 超时检查 */
    if (status != AS60X_OK) {
        my_printf(&huart1, "检测超时，未检测到手指\r\n");
        return AS60X_NO_FINGER;
    }

    /* 生成特征 */
    my_printf(&huart1, "正在生成特征...\r\n");
    status = AS60x_GenChar(CHAR_BUFFER1);
    if (status != AS60X_OK) {
        my_printf(&huart1, "⚠️ 生成特征失败 (错误码: 0x%02X) - 可能手指拿开太快！\r\n", status);
        return status;
    }
    my_printf(&huart1, "特征生成成功！\r\n");

    /* 搜索指纹库 */
    my_printf(&huart1, "正在搜索指纹库...\r\n");
    status = AS60x_Search(CHAR_BUFFER1, 0, 1000, page_id, score);
    if (status == AS60X_OK) {
        my_printf(&huart1, "✓ 验证成功! 匹配到 ID: %d, 分数: %d\r\n", *page_id, *score);
    } else {
        my_printf(&huart1, "✗ 验证失败，未找到匹配指纹 (错误码: 0x%02X)\r\n", status);
    }
    return status;
}

/**
 * @brief 获取有效指纹模板数量
 * @param count 输出：有效模板数量
 * @return AS60X_OK 成功获取
 * @note 发送0x1D指令，返回当前已存储的指纹数量
 */
AS60x_Status AS60x_GetValidTmplNum(uint16_t* count) {
    uint8_t payload[1];
    uint8_t buf[32];
    uint16_t len;
    AS60x_Status status;
    
    /* 检查参数 */
    if (!count) {
        return AS60X_TIMEOUT;
    }
    
    /* 构造命令包 */
    payload[0] = PS_VALID_TMPL_NUM;
    AS60x_SendPacket(0x01, payload, 1);
    
    /* 接收应答包 */
    status = AS60x_ReceivePacket(buf, &len, 500);
    if (status != AS60X_OK) {
        my_printf(&huart1, "[AS608] 获取指纹数量超时\r\n");
        return AS60X_TIMEOUT;
    }
    
    /* 检查应答码（buf[9]是确认码，buf[0]是包头0xEF） */
    if (len < 12 || buf[9] != PS_OK) {
        my_printf(&huart1, "[AS608] 获取指纹数量失败，应答码: 0x%02X\r\n", (len >= 10) ? buf[9] : 0xFF);
        return AS60X_ERROR;
    }
    
    /* 解析数量（2字节，大端序，从buf[10]开始是数据） */
    *count = (buf[10] << 8) | buf[11];
    
    my_printf(&huart1, "[AS608] 当前有效指纹数量: %u\r\n", *count);
    return AS60X_OK;
}

/**
 * @brief 删除指定范围的指纹模板
 * @param page_id 起始页码（ID）
 * @param num 删除数量（删除page_id到page_id+num-1的模板）
 * @return AS60X_OK 表示删除成功
 */
AS60x_Status AS60x_DeleteChar(uint16_t page_id, uint16_t num) {
    uint8_t payload[5];
    uint8_t buf[32];
    uint16_t len;
    AS60x_Status status;
    
    /* 构造命令包 */
    payload[0] = PS_DELET_CHAR;
    payload[1] = (uint8_t)(page_id >> 8);
    payload[2] = (uint8_t)page_id;
    payload[3] = (uint8_t)(num >> 8);
    payload[4] = (uint8_t)num;
    AS60x_SendPacket(0x01, payload, 5);
    
    /* 接收应答包 */
    status = AS60x_ReceivePacket(buf, &len, 1000);
    if (status != AS60X_OK) {
        my_printf(&huart1, "[AS608] 删除指纹超时\r\n");
        return AS60X_TIMEOUT;
    }
    
    /* 检查应答码（buf[9]是确认码，与其他函数一致） */
    if (len >= 10 && buf[9] == PS_OK) {
        my_printf(&huart1, "[AS608] 删除指纹ID %u成功 (数量: %u)\r\n", page_id, num);
        return AS60X_OK;
    } else {
        /* 根据应答码返回具体错误信息 */
        if (len >= 10) {
            my_printf(&huart1, "[AS608] 删除指纹失败，应答码: 0x%02X", buf[9]);
            switch (buf[9]) {
                case PS_DELET_TMPL_FAIL:
                    my_printf(&huart1, " (删除模板失败/ID不存在)\r\n");
                    break;
                case PS_ADDR_OVER_RANGE:
                    my_printf(&huart1, " (地址越界)\r\n");
                    break;
                default:
                    my_printf(&huart1, " (未知错误)\r\n");
                    break;
            }
        } else {
            my_printf(&huart1, "[AS608] 删除指纹失败，未收到完整应答 (len=%u)\r\n", len);
        }
        return AS60X_ERROR;
    }
}