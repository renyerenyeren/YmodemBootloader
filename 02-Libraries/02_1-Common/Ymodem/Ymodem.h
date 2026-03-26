//
// Created by capting on 2025/12/23.
//

#ifndef BOOTLOADER_DEMO_YMODEM_MYSELF_H
#define BOOTLOADER_DEMO_YMODEM_MYSELF_H

#include "stdint.h"
#include "stddef.h"

// -------------------------- 宏定义（需根据硬件/协议调整） --------------------------
// Ymodem协议字符定义
#define SOH             0x01    // 128字节数据包起始
#define STX             0x02    // 1024字节数据包起始
#define EOT             0x04    // 传输结束
#define ACK             0x06    // 确认
#define NAK             0x15    // 否定确认
#define CA              0x18    // 取消
#define CRC16           0x43    // 'C'，CRC16校验请求
#define ABORT1          0x41    // 'A'，中止
#define ABORT2          0x61    // 'a'，中止

// 数据包参数
#define PACKET_SIZE     128     // SOH对应的数据包大小
#define PACKET_1K_SIZE  1024    // STX对应的数据包大小
#define PACKET_OVERHEAD 4       // 数据包头部开销：序号(1)+反序号(1)+CRC16(2)（原3改为4，适配实际CRC长度）
#define PACKET_SEQNO_INDEX 1    // 序号索引（data[1]）
#define PACKET_SEQNO_COMP_INDEX 2 // 反序号索引（data[2]）
#define PACKET_DATA_INDEX   3       // 数据区起始索引（data[3]）

// 文件名与大小限制
#define FILE_NAME_LENGTH 256    // 文件名最大长度
#define FILE_SIZE_LENGTH 16     // 文件大小字符串最大长度

// 超时与错误配置
#define NAK_TIMEOUT     1000    // 串口接收超时时间（ms）
#define MAX_ERRORS      5       // 最大错误重试次数

// Flash参数配置
#define FLASH_START_ADDR 0x000000  // Flash起始写入地址
#define FLASH_32K_BLOCK_SIZE 0x8000 // 32K块大小（32768字节）
#define FLASH_PAGE_SIZE    256      // Flash页大小（W25Q64的页大小）
#define FLASH_ALL_SIZE     0x800000 // W25Q64总大小（8MB）

// 全局变量
// 定义接收单个字节的内部超时时间（毫秒）
#define BYTE_RECEIVE_TIMEOUT_MS 100

// 定义Ymodem操作的返回状态枚举
typedef enum
{
    YMODEM_RESULT_OK = 0, // 操作成功 (注意：与文件大小0区分开)
    YMODEM_ERROR_TIMEOUT = -1, // 超时或接收错误
    YMODEM_USER_ABORT = -3, // 用户中止 (改为负数，与文件大小不冲突)
    YMODEM_ERROR_FILE_TOO_LARGE = -5, // 文件大小超出预分配空间
    YMODEM_ERROR_FLASH_WRITE_FAILED = -4, // Flash写入失败
    YMODEM_ERROR_SENDER_ABORT = -6, // 发送方中止 (改为负数)
    YMODEM_ERROR_FLASH_ERASE_FAILED = -2, // Flash擦除失败
    YMODEM_ERROR_FILE_SIZE_EXCEEDS_FLASH = -7, // 文件大小超出总Flash容量 (改为负数)
    YMODEM_ERROR_CRC = -8
} YmodemResult_t;

#ifdef __cplusplus
extern "C" {
#endif
uint8_t uart_send_8bit(uint8_t byte);

uint8_t uart_receive_8bit(uint8_t *receive_data, uint32_t timeout);

uint8_t Flash_write(uint8_t *page_buffer, uint32_t flash_addr,
                    uint32_t buffer_size);

int32_t Ymodem_Receive(uint32_t erased_size);

uint16_t Calculate_CRC16(const uint8_t *data, size_t length);
#ifdef __cplusplus
}
#endif


#endif //BOOTLOADER_DEMO_YMODEM_MYSELF_H
