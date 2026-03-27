//
// Created by redmiX on 2026/3/27.
//

#ifndef BOOTLOADER_YMODEM_H
#define BOOTLOADER_YMODEM_H

//******************************** Includes *********************************//
#include <stdint.h>
#include <stddef.h>
//******************************** Includes *********************************//
//---------------------------------------------------------------------------//
//******************************** Defines **********************************//
/** Ymodem协议常量定义 */
#define SOH     0x01    ///< 128字节数据包起始符
#define STX     0x02    ///< 1024字节数据包起始符
#define EOT     0x04    ///< 传输结束符
#define ACK     0x06    ///< 应答
#define NAK     0x15    ///< 重传请求
#define CAN     0x18    ///< 取消传输
#define CA      0x43    ///< 'C'字符，请求CRC模式

/** Ymodem协议参数 */
#define YMODEM_PACKET_SIZE_128    128    ///< SOH包数据长度
#define YMODEM_PACKET_SIZE_1024   1024   ///< STX包数据长度
#define YMODEM_MAX_RETRY          5      ///< 最大重试次数
#define YMODEM_RX_TIMEOUT_MS      1000   ///< 接收超时时间(毫秒)
#define YMODEM_FILE_NAME_MAX_LEN  64     ///< 文件名最大长度

/** Ymodem数据包最大长度 (1包头 + 1序号 + 1反序号 + 1024数据 + 2CRC) */
#define YMODEM_MAX_PACKET_SIZE    1029
//******************************** Defines **********************************//
//---------------------------------------------------------------------------//
//******************************** Typedefs *********************************//
/**
 * @brief Ymodem接收状态枚举
 */
typedef enum
{
    YMODEM_STATE_IDLE = 0,        ///< 空闲状态
    YMODEM_STATE_INIT,            ///< 初始化阶段(接收文件信息包)
    YMODEM_STATE_RX_DATA,         ///< 数据接收阶段
    YMODEM_STATE_FINISH,          ///< 完成阶段
    YMODEM_STATE_ABORT            ///< 中止状态
} ymodem_state_t;

/**
 * @brief Ymodem文件信息结构体
 */
typedef struct
{
    char     file_name[YMODEM_FILE_NAME_MAX_LEN];  ///< 文件名
    uint32_t file_size;                            ///< 文件大小(字节)
} ymodem_file_info_t;

/**
 * @brief Ymodem数据包结构体 (零拷贝设计)
 */
typedef struct
{
    uint8_t  header;           ///< 包头 (SOH/STX/EOT/CAN)
    uint8_t  seq_num;          ///< 包序号
    uint8_t  seq_num_compl;    ///< 包序号反码
    uint8_t  *data;            ///< 指向实际数据的指针 (指向UART DMA缓冲区或静态缓冲区)
    uint16_t data_len;         ///< 数据长度 (128或1024)
    uint16_t crc16;            ///< CRC16校验值
} ymodem_packet_t;
//******************************** Typedefs *********************************//
//---------------------------------------------------------------------------//
//**************************** Interface Structs ****************************//
//**************************** Interface Structs ****************************//
//---------------------------------------------------------------------------//
//******************************** Classes **********************************//
//******************************** Classes **********************************//
//---------------------------------------------------------------------------//
//**************************** Extern Variables *****************************//
//**************************** Extern Variables *****************************//
//---------------------------------------------------------------------------//
//******************************** 函数声明 ***********************************//
/**
 * @brief Ymodem协议接收入口函数
 * @param base_addr Flash写入基地址 (需预先擦除)
 * @param max_size Flash最大可写入字节数
 * @return 接收到的文件大小(字节)，失败返回-1
 * @note 此函数会阻塞，直到Ymodem传输完成或超时中止
 * @note 零拷贝设计：数据直接从UART DMA缓冲区校验后写入Flash
 */
int32_t Ymodem_Receive(uint32_t base_addr, uint32_t max_size);

/**
 * @brief 获取文件信息结构体指针
 * @return 文件信息结构体指针
 */
const ymodem_file_info_t* Ymodem_GetFileInfo(void);

/**
 * @brief 计算CRC16校验码(XMODEM多项式)
 * @param data 数据缓冲区
 * @param len 数据长度
 * @return CRC16校验值
 */
uint16_t Ymodem_CRC16(const uint8_t *data, uint16_t len);
//******************************** 函数声明 ***********************************//

#endif //BOOTLOADER_YMODEM_H
