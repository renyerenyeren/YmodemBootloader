#include "Ymodem.h"
#include "string.h"
#include "elog.h"
#ifdef LOG_TAG
#undef LOG_TAG
#define LOG_TAG "Ymodem"
#endif

char file_name[FILE_NAME_LENGTH];  // 存储接收的文件名
int32_t app_size = 0;              // 存储文件大小

// Ymodem接收上下文结构体
typedef struct {
    uint8_t *packet_data_ptr;      // 指向接收数据包的缓冲区
    uint8_t *file_size_str_ptr;    // 指向文件大小字符串的缓冲区
    uint8_t *page_buffer_ptr;      // 指向页缓存的指针
    uint32_t flash_addr;           // 当前Flash写入地址
    uint32_t buffer_offset;        // 当前缓存偏移
    int32_t file_size;             // 文件总大小
    uint32_t erased_size;          // 已擦除空间大小
    uint8_t session_done;          // 会话是否完成
    uint8_t file_done;             // 当前文件是否完成
    uint8_t errors;                // 错误计数
    uint8_t session_begin;         // 会话是否已开始
    uint8_t packets_received;      // 已接收的数据包数量
} YmodemContext_t;

// ===================== 工具函数 =====================
/**
 * @brief 解析字符串为整数（文件大小）
 */
void Str2Int(uint8_t *str, int32_t *size) {
    *size = 0;
    while (*str >= '0' && *str <= '9') {
        *size = *size * 10 + (*str - '0');
        str++;
    }
}

/**
 * @brief 计算CRC16校验值（XMODEM标准）
 */
uint16_t Calculate_CRC16(const uint8_t *data, size_t length) {
    uint16_t crc = 0x0000;  // XMODEM标准初始值
    for (size_t i = 0; i < length; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000) {
                crc = (crc << 1) ^ 0x1021;  // 多项式0x1021
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

// ===================== 数据包接收与解析 =====================
/**
 * @brief 接收Ymodem协议单个数据包并完成解包、校验
 */
static YmodemResult_t Receive_Packet(uint8_t *data, int32_t *length, uint32_t timeout) {
    uint16_t i = 0, packet_size = 0;
    uint8_t c = 0;
    *length = 0;

    // 1. 解析包头标识
    if (uart_receive_8bit(&c, timeout) != 0) {
        return YMODEM_ERROR_TIMEOUT;
    }

    // 2. 根据包头标识解析数据包类型
    switch (c) {
        case SOH:
            packet_size = PACKET_SIZE;  // 128字节
            break;
        case STX:
            packet_size = PACKET_1K_SIZE;  // 1024字节
            break;
        case EOT:
            return YMODEM_RESULT_OK;  // 传输结束
        case CA:  // 中止传输
            if ((uart_receive_8bit(&c, BYTE_RECEIVE_TIMEOUT_MS) == 0) && (c == CA)) {
                *length = -1;  // 标记中止传输
                return YMODEM_RESULT_OK;
            } else {
                return YMODEM_ERROR_TIMEOUT;
            }
        case ABORT1:  // 用户中止
        case ABORT2:
            return YMODEM_USER_ABORT;
        default:
            return YMODEM_ERROR_TIMEOUT;
    }

    // 3. 接收数据包内容
    data[0] = c;  // 存储包头

    for (i = 1; i <= (packet_size + PACKET_OVERHEAD); i++) {
        if (uart_receive_8bit(data + i, BYTE_RECEIVE_TIMEOUT_MS) != 0) {
            return YMODEM_ERROR_TIMEOUT;
        }
    }

    // 4. 数据包校验
    // 4.1 校验数据包序号
    if (data[PACKET_SEQNO_INDEX] != ((data[PACKET_SEQNO_COMP_INDEX] ^ 0xff) & 0xff)) {
        return YMODEM_ERROR_TIMEOUT;
    }

    // 4.2 CRC校验
    uint16_t calculated_crc = Calculate_CRC16(&data[PACKET_DATA_INDEX], packet_size);
    uint16_t received_crc = ((uint16_t)data[packet_size + 4] << 8) | (uint16_t)data[packet_size + 3];

    if (calculated_crc != received_crc) {
        return YMODEM_ERROR_TIMEOUT;
    }

    // 5. 解包完成
    *length = packet_size;
    return YMODEM_RESULT_OK;
}

// ===================== 会话初始化 =====================
/**
 * @brief 初始化接收会话
 */
static void Initialize_Receive_Session(YmodemContext_t *context) {
    uart_send_8bit(CRC16);  // 发送C请求以启用CRC16模式
    context->flash_addr = FLASH_START_ADDR;
    context->buffer_offset = 0;
    context->session_done = 0;
    context->file_done = 0;
    context->errors = 0;
    context->session_begin = 0;
    context->packets_received = 0;
    context->file_size = 0;
}

// ===================== 文件头处理 =====================
/**
 * @brief 解析Ymodem协议文件头数据包
 */
static YmodemResult_t Process_File_Header(YmodemContext_t *context) {
    // 1. 判断文件头有效性
    if (context->packet_data_ptr[PACKET_DATA_INDEX] != 0) {
        // 2. 提取文件名
        int32_t i;
        uint8_t *file_ptr;

        for (i = 0, file_ptr = context->packet_data_ptr + PACKET_DATA_INDEX;
             (*file_ptr != 0) && (i < FILE_SIZE_LENGTH - 1);) {
            file_name[i++] = *file_ptr++;
        }
        file_name[i] = '\0';
        file_ptr++;

        // 3. 提取文件大小
        for (i = 0; (*file_ptr != ' ') && (*file_ptr != 0) && (i < FILE_SIZE_LENGTH);) {
            context->file_size_str_ptr[i++] = *file_ptr++;
        }
        context->file_size_str_ptr[i] = '\0';

        // 4. 转换文件大小
        Str2Int(context->file_size_str_ptr, &context->file_size);
        app_size = context->file_size;

        // 5. 文件大小合法性校验
        if (context->file_size > (int32_t)context->erased_size) {
            uart_send_8bit(CA);
            uart_send_8bit(CA);
            return YMODEM_ERROR_FILE_TOO_LARGE;
        }

        // 6. 协议应答
        uart_send_8bit(ACK);
        uart_send_8bit(CRC16);
    } else {
        // 空文件名表示会话结束
        uart_send_8bit(ACK);
        return YMODEM_RESULT_OK;
    }

    return YMODEM_RESULT_OK;
}

// ===================== 数据处理 =====================
/**
 * @brief 处理Ymodem数据数据包，将有效数据分页写入Flash
 */
static YmodemResult_t Process_Data_Packet(YmodemContext_t *context, int32_t packet_length) {
    uint8_t *data_ptr = context->packet_data_ptr + PACKET_DATA_INDEX;

    // 1. 计算数据边界
    uint32_t total_written = context->flash_addr - FLASH_START_ADDR + context->buffer_offset;
    int32_t remaining_file = context->file_size - total_written;
    int32_t remaining_data = packet_length;

    // 2. 数据截断（防止脏数据）
    if (remaining_file < remaining_data && remaining_file > 0) {
        remaining_data = remaining_file;
    } else if (remaining_file <= 0) {
        remaining_data = 0;
    }

    // 3. 分页写入Flash
    while (remaining_data > 0) {
        uint32_t buffer_remaining = FLASH_PAGE_SIZE - context->buffer_offset;
        uint32_t write_size = (remaining_data < buffer_remaining) ?
                              remaining_data : buffer_remaining;

        // 3.1 越界保护
        if ((context->flash_addr - FLASH_START_ADDR + context->buffer_offset + write_size) >
            context->erased_size) {
            uart_send_8bit(CA);
            uart_send_8bit(CA);
            return YMODEM_ERROR_FILE_TOO_LARGE;
        }

        // 3.2 填充缓冲区
        memcpy(context->page_buffer_ptr + context->buffer_offset, data_ptr, write_size);
        context->buffer_offset += write_size;
        data_ptr += write_size;
        remaining_data -= write_size;

        // 3.3 缓冲区满页处理
        if (context->buffer_offset == FLASH_PAGE_SIZE) {
            if (Flash_write(context->page_buffer_ptr, context->flash_addr, FLASH_PAGE_SIZE) != 0) {
                uart_send_8bit(CA);
                uart_send_8bit(CA);
                return YMODEM_ERROR_FLASH_WRITE_FAILED;
            }
            context->flash_addr += FLASH_PAGE_SIZE;
            context->buffer_offset = 0;
        }
    }

    return YMODEM_RESULT_OK;
}

// ===================== 收尾处理 =====================
/**
 * @brief 完成剩余数据写入（对齐处理）
 */
static YmodemResult_t Finalize_Page_Write(YmodemContext_t *context) {
    if (context->buffer_offset > 0) {
        // 1. 对齐处理（按4字节对齐）
        uint32_t aligned_size = ((context->buffer_offset + 3) / 4) * 4;

        // 2. 填充空白区域
        if (aligned_size > context->buffer_offset) {
            memset(context->page_buffer_ptr + context->buffer_offset, 0xFF,
                   aligned_size - context->buffer_offset);
        }

        // 3. 写入Flash
        if (Flash_write(context->page_buffer_ptr, context->flash_addr, aligned_size) != 0) {
            uart_send_8bit(CA);
            uart_send_8bit(CA);
            return YMODEM_ERROR_FLASH_WRITE_FAILED;
        }

        // 4. 更新状态
        context->flash_addr += aligned_size;
        context->buffer_offset = 0;
    }

    return YMODEM_RESULT_OK;
}

// ===================== 错误处理 =====================
/**
 * @brief 处理Ymodem传输过程中的错误和重试逻辑
 */
static YmodemResult_t Handle_Error_Condition(YmodemContext_t *context) {
    if (context->session_begin > 0) {
        context->errors++;
    }

    if (context->errors > MAX_ERRORS) {
        uart_send_8bit(CA);
        uart_send_8bit(CA);
        return YMODEM_ERROR_TIMEOUT;
    }

    uart_send_8bit(CRC16);  // 请求重发
    return YMODEM_RESULT_OK;
}

// ===================== 主接收函数 =====================
/**
 * @brief Ymodem协议主接收函数
 */
int32_t Ymodem_Receive(uint32_t erased_size) {
    // 1. 定义缓冲区
    uint8_t packet_data[PACKET_1K_SIZE + PACKET_OVERHEAD + 2];
    uint8_t file_size_str[FILE_SIZE_LENGTH];
    uint8_t page_buffer[FLASH_PAGE_SIZE] __attribute__((aligned(4)));

    // 2. 初始化上下文
    YmodemContext_t context = {0};
    context.packet_data_ptr = packet_data;
    context.file_size_str_ptr = file_size_str;
    context.page_buffer_ptr = page_buffer;
    context.erased_size = erased_size;

    Initialize_Receive_Session(&context);

    // 3. 主会话循环
    while (!context.session_done) {
        context.file_done = 0;
        context.packets_received = 0;

        // 4. 单文件接收循环
        while (!context.file_done) {
            int32_t packet_length = 0;
            YmodemResult_t result = Receive_Packet(context.packet_data_ptr,
                                                   &packet_length, NAK_TIMEOUT);

            switch (result) {
                case YMODEM_RESULT_OK:  // 数据包接收成功
                    context.errors = 0;  // 重置错误计数

                    if (packet_length == -1) {  // 传输取消
                        uart_send_8bit(ACK);
                        return 0;
                    } else if (packet_length == 0) {  // 文件传输结束
                        uart_send_8bit(ACK);

                        // 收尾写入
                        YmodemResult_t finalize_result = Finalize_Page_Write(&context);
                        if (finalize_result != YMODEM_RESULT_OK) {
                            return finalize_result;
                        }

                        context.file_done = 1;
                    } else {  // 有效数据数据包
                        // 校验数据包序号
                        if ((context.packet_data_ptr[PACKET_SEQNO_INDEX] & 0xff) !=
                            (context.packets_received & 0xff)) {
                            uart_send_8bit(NAK);
                        } else {
                            if (context.packets_received == 0) {  // 文件头数据包
                                YmodemResult_t header_result = Process_File_Header(&context);
                                if (header_result == YMODEM_RESULT_OK) {
                                    // 检查是否为空文件名（会话结束）
                                    if (context.packet_data_ptr[PACKET_DATA_INDEX] == 0) {
                                        context.file_done = 1;
                                        context.session_done = 1;
                                    }
                                } else if (header_result != YMODEM_RESULT_OK) {
                                    return header_result;
                                }
                            } else {  // 数据数据包
                                YmodemResult_t data_result = Process_Data_Packet(&context,
                                                                                 packet_length);
                                if (data_result != YMODEM_RESULT_OK) {
                                    return data_result;
                                }
                                uart_send_8bit(ACK);
                            }

                            context.packets_received++;
                            context.session_begin = 1;
                        }
                    }
                    break;

                case YMODEM_USER_ABORT:  // 发送方主动中止
                    uart_send_8bit(CA);
                    uart_send_8bit(CA);
                    return YMODEM_ERROR_SENDER_ABORT;

                default: {  // 其他错误
                    YmodemResult_t error_result = Handle_Error_Condition(&context);
                    if (error_result != YMODEM_RESULT_OK) {
                        return error_result;
                    }
                    break;
                }
            }
        }
    }

    // 5. 返回接收的文件总大小
    return (int32_t)context.file_size;
}