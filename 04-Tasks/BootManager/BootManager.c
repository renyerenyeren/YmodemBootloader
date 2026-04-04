//
// Created by redmiX on 2026/3/28.
//

//******************************** Includes *********************************//
#include "BootManager.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "AES.h"
#include "at24c02_driver.h"
#include "internal_flash.h"
#include "stm32f4xx.h"
#include "gpio.h"
#include "main.h"
#include "w25q16_driver.h"
#include "Ymodem.h"
//******************************** Includes *********************************//
//---------------------------------------------------------------------------//
//******************************** Defines **********************************//
#ifdef  LOG_TAG
#undef  LOG_TAG
#define LOG_TAG       "BootManager"
#else
#define LOG_TAG       "BootManager"
#endif
//******************************** Defines **********************************//
//---------------------------------------------------------------------------//
//******************************** Macros ***********************************//
#define BOOT_DEBUG
#if defined(BOOT_DEBUG) && defined(MYDEBUG)
#define LOG_DEBUG(fmt, ...)  printf("[%s][%s:%d][DEBUG] " fmt "\r\n", \
                             LOG_TAG, __func__, __LINE__, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...)  printf("[%s][%s:%d][ERROR] " fmt "\r\n", \
                             LOG_TAG, __func__, __LINE__, ##__VA_ARGS__)
#else
#define LOG_DEBUG(fmt, ...)   ((void)0)
#define LOG_ERROR(fmt, ...)   ((void)0)
#endif
//******************************** Macros ***********************************//
//---------------------------------------------------------------------------//
//******************************** 函数声明   *********************************//
static void BootLoader_Clear_optimized(void);
//******************************** 函数声明   *********************************//
//---------------------------------------------------------------------------//
//******************************** Variables ********************************//
unsigned char IV[16]={
0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32
};
unsigned char Key[32]={
0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,
0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32
};

uint8_t  g_MemReadbuffer[4096];
//******************************** Variables ********************************//
//---------------------------------------------------------------------------//
//******************************** Functions ********************************//
/**
 * @brief  清理Bootloader相关资源，为跳转到应用程序做准备
 * @note   该函数会禁用所有Bootloader使用的外设，包括UART、I2C、SPI、DMA等，
 *         并复位所有GPIO配置，关闭GPIO时钟，确保跳转到应用程序后不会发生冲突
 * @param  无
 * @retval 无
 */
static void BootLoader_Clear_optimized(void)
{
    // 1. 禁用UART1外设
    LL_USART_Disable(USART1);
    LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_USART1);
    NVIC_DisableIRQ(USART1_IRQn);

    // 2. 禁用I2C1外设
    LL_I2C_Disable(I2C1);
    LL_APB1_GRP1_DisableClock(LL_APB1_GRP1_PERIPH_I2C1);

    // 3. 禁用SPI1外设
    LL_SPI_Disable(SPI1);
    LL_APB2_GRP1_DisableClock(LL_APB2_GRP1_PERIPH_SPI1);

    // 4. 禁用DMA2流并关闭时钟
    LL_DMA_DisableStream(DMA2, LL_DMA_STREAM_2);
    LL_DMA_DisableStream(DMA2, LL_DMA_STREAM_7);
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_DMA2);
    NVIC_DisableIRQ(DMA2_Stream2_IRQn);
    NVIC_DisableIRQ(DMA2_Stream7_IRQn);

    // 5. 复位GPIO配置
    // 复位GPIOA (UART1: PA9/PA10)
    LL_GPIO_DeInit(GPIOA);

    // 复位GPIOB (I2C1: PB6/PB7, SPI1: PB3/PB4/PB5, SPI1片选: PB0)
    LL_GPIO_DeInit(GPIOB);

    // 复位GPIOE (按键输入gpio)
    LL_GPIO_DeInit(GPIOE);

    // 复位GPIOH (仅使能时钟)
    LL_GPIO_DeInit(GPIOH);

    // 6. 关闭GPIO时钟
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOA);
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOB);
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOH);
}

/**
 * @brief  跳转到应用程序执行
 * @note   该函数会检查应用程序栈顶指针的有效性，然后执行以下操作：
 *         1. 关闭中断
 *         2. 清理Bootloader相关资源
 *         3. 切换主堆栈指针(MSP)到应用程序栈顶
 *         4. 重定向中断向量表到应用程序区域
 *         5. 再次清理资源
 *         6. 执行跳转到应用程序
 * @param  无
 * @retval 无
 */
void JumpToApp(void)
{
    // 1. 获取应用程序栈顶指针（地址偏移0处）
    uint32_t app_stack_top = *(uint32_t *)(APP_START_ADDR);

    // 2. 打印调试信息，验证地址和栈顶值
    // LOG_DEBUG("读取到的应用栈顶：%lx\r\n", app_stack_top);

    // 3. 校验栈顶指针是否在合法的RAM范围内
    if (app_stack_top >= 0x20000000 && app_stack_top <= 0x20020000)
    {
        // 定义函数指针类型
        typedef void (*pFunction)(void);
        // 4. 获取应用程序复位中断服务程序地址（地址偏移4处）
        pFunction JumpToApplication = (pFunction)*(uint32_t *)(APP_START_ADDR+4);
        // 5. 关闭中断
        __disable_irq();
        // 6. 清理Bootloader相关资源
        BootLoader_Clear_optimized();
        // 7. 切换主堆栈指针(MSP)到应用程序栈顶
        __set_MSP(app_stack_top);
        // 8. 重定向中断向量表到应用程序区域
        SCB->VTOR = APP_START_ADDR;
        // 9. 再次清理资源（此时已使用App栈，安全）
        BootLoader_Clear_optimized();
        // 10. 执行跳转，进入应用程序
        JumpToApplication();
    }
    else
    {
        LOG_ERROR("应用栈顶无效！跳过跳转\r\n");
    }
}

/**
 * @brief  OTA状态管理器，根据当前OTA状态执行相应操作
 * @note   该函数从EEPROM读取OTA状态，并根据状态执行不同操作：
 *         1. NO_APP_UPDATE: 无更新状态，检查按键，接收新固件，备份旧固件，更新固件
 *         2. APP_DOWNLOADING: 下载中状态，处理下载失败情况，重新下载固件
 *         3. APP_DOWNLOAD_COMPLETE: 下载完成状态，处理固件解密、备份和更新
 * @param  无
 * @retval 无
 */
void OTA_StateManager(void)
{
    // 1. 初始化OTA状态和相关变量
    uint8_t ota_state = NO_APP_UPDATE;      // OTA状态：无更新、下载中、下载完成
    uint32_t new_fl_size = 0;               // 新固件大小
    uint32_t old_fl_size = 0;               // 旧固件大小
    OTA_Status_t ret;                       // OTA操作返回状态

    // 2. 从EEPROM读取OTA状态
    AT24C_ReadOneByte(EEPROM_OTA_STATE_ADDR, &ota_state);

    // 3. 根据OTA状态执行不同操作
    switch (ota_state)
    {
    case NO_APP_UPDATE:
        // 1 检查是否有按键按下，若无则直接跳转到应用程序
        if (!KeScan())
        {
            JumpToApp();
        }

        // 2 通过Ymodem协议接收新固件到外部Flash的A区
        new_fl_size = Ymodem_Receive(BLOCK_A_START_ADDR, MAX_APP_SIZE);
        if (new_fl_size <= 0)
        {
            LOG_ERROR("Ymodem receive failed");
            JumpToApp();
        }

        // // 3 将A区的加密固件解密并写入B区
        // ret = ExA_To_ExB_AES(&new_fl_size);
        // if (ret != OTA_OK)
        // {
        //     LOG_ERROR("Boot dowload failed");
        //     JumpToApp();
        // }
        //
        // // 4 从EEPROM读取当前应用大小，并将当前应用备份到A区
        // AT24C_ReadBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        // // ret = App_To_ExA(old_fl_size);
        // ret = App_To_ExA(17816);  //因为是第一次下载,当前appsize直接手动写入了
        // if (ret != OTA_OK)
        // {
        //     LOG_ERROR("app back up error");
        //     JumpToApp();
        // }
        //
        // // 5 将B区的新固件写入内部Flash并跳转到应用
        // ExB_To_App(new_fl_size);
        // AT24C_WriteBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&new_fl_size, 4);
        // JumpToApp();
        //
        // ExA_To_App(old_fl_size);
        // AT24C_WriteBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        // JumpToApp();

        ExA_To_App(new_fl_size);
        // AT24C_WriteBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        JumpToApp();

        break;

    case APP_DOWNLOADING:
        // 1 重新通过Ymodem协议接收固件
        new_fl_size = Ymodem_Receive(BLOCK_A_START_ADDR, MAX_APP_SIZE);
        if (new_fl_size <= 0)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        // 2 解密固件并写入B区
        ret = ExA_To_ExB_AES(&new_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        // 3 将B区的新固件写入内部Flash并跳转到应用
        ExB_To_App(new_fl_size);
        AT24C_WriteBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&new_fl_size, 4);
        JumpToApp();

        break;

    case APP_DOWNLOAD_COMPLETE:
        // 1 从EEPROM读取新固件大小
        AT24C_ReadBytes(EEPROM_NEW_APP_SIZE_ADDR, (uint8_t *)&new_fl_size, 4);
        if (new_fl_size == 0 || new_fl_size > MAX_APP_SIZE)
        {
            LOG_ERROR("Invalid new app size");
            JumpToApp();
        }

        // 2 解密A区的固件并写入B区
        ret = ExA_To_ExB_AES(&new_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        // 3 从EEPROM读取当前应用大小，并将当前应用备份到A区
        AT24C_ReadBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        ret = App_To_ExA(old_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("app back up error");
            JumpToApp();
        }

        // 4 将B区的新固件写入内部Flash并跳转到应用
        ExB_To_App(new_fl_size);
        AT24C_WriteBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&new_fl_size, 4);
        JumpToApp();

        break;
    }
}

/**
 * @brief  将外部Flash A区的加密固件解密并写入B区 (适配 .mxxx 格式)
 * @note   协议格式: [4字节自定义Len][自定义Data][4字节固件Len][固件Data] -> AES加密
 * @param  fl_size: 预期的固件大小（用于前置校验）
 * @retval OTA_Status_t: OTA操作状态
 */
OTA_Status_t ExA_To_ExB_AES(uint32_t *fl_size)
{
    // 1. 变量定义
    w25q_status_t status;
    uint32_t total_read_enc = 0;       // 已读取的密文总字节数
    uint32_t total_written_plain = 0;  // 已写入B区的有效明文字节数

    // 解密相关的状态变量
    uint8_t  aes_iv_copy[16];          // IV 副本
    uint8_t *p_iv = aes_iv_copy;

    // 从解密后的头中提取的信息
    uint32_t custom_data_len = 0;
    uint32_t real_firmware_size = 0;
    uint32_t real_firmware_offset = 0;

    // ==========================================
    // 【修改点 1】前置校验：先检查传入参数的有效性
    // ==========================================
    if (*fl_size == 0 || *fl_size > MAX_APP_SIZE) {
        LOG_ERROR("Input fl_size invalid: %u", fl_size);
        return OTA_ERR_SIZE_INVALID;
    }

    // 2. 第一阶段：预解密头部，获取真实信息
    uint32_t header_read_len = 256;

    // 2.1 读取头部密文
    status = W25Q16_ReadData(BLOCK_A_START_ADDR, g_MemReadbuffer, header_read_len);
    if (status != W25Q_OK) return OTA_ERR_READ_FAILED;

    // 2.2 解密头部 (临时 IV)
    uint8_t temp_iv[16];
    memcpy(temp_iv, IV, 16);
    for (uint32_t i = 0; i < header_read_len; i += 16) {
        Aes_IV_key256bit_Decode(temp_iv, g_MemReadbuffer + i, Key);
    }

    // 2.3 解析头部
    custom_data_len = *(uint32_t*)g_MemReadbuffer;
    uint32_t fw_len_offset = 4 + custom_data_len;
    real_firmware_size = *(uint32_t*)(g_MemReadbuffer + fw_len_offset);
    real_firmware_offset = fw_len_offset + 4;

    // ==========================================
    // 【修改点 2】核心校验：传入的长度 必须大于 解密后头部的长度，因为加密后的固件有填充
    // ==========================================
    if (real_firmware_size > *fl_size) {
        LOG_ERROR("Size Mismatch! Input:%u, Header:%u", *fl_size, real_firmware_size);
        return OTA_ERR_SIZE_INVALID;
    }
    *fl_size = real_firmware_size;

    // 再次校验大小合理性 (防止 Header 也是乱码导致的巧合)
    if (real_firmware_size == 0 || real_firmware_size > MAX_APP_SIZE) {
        LOG_ERROR("FW size in header invalid: %u", real_firmware_size);
        return OTA_ERR_SIZE_INVALID;
    }

    LOG_DEBUG("Header OK: InputSize=%u, FwSize=%u, CustomLen=%u", *fl_size, real_firmware_size, custom_data_len);

    // 3. 第二阶段：正式流式解密 & 搬运
    memcpy(aes_iv_copy, IV, 16);
    p_iv = aes_iv_copy;
    total_read_enc = 0;
    uint32_t plain_global_cursor = 0;

    while (total_written_plain < real_firmware_size)
    {
        // 3.1 读取密文
        uint32_t read_len = 4096;
        status = W25Q16_ReadData(BLOCK_A_START_ADDR + total_read_enc,
                                  g_MemReadbuffer, read_len);
        if (status != W25Q_OK) return OTA_ERR_READ_FAILED;

        // 3.2 解密
        for (uint32_t i = 0; i < read_len; i += 16) {
            Aes_IV_key256bit_Decode(p_iv, g_MemReadbuffer + i, Key);
        }

        // 3.3 计算当前块的有效写入范围
        uint32_t buf_start = 0;

        // 跳过头部
        if (plain_global_cursor < real_firmware_offset) {
            uint32_t skip = real_firmware_offset - plain_global_cursor;
            buf_start = (skip > read_len) ? read_len : skip;
        }

        // 计算写入长度
        uint32_t bytes_left = real_firmware_size - total_written_plain;
        uint32_t valid_bytes = read_len - buf_start;
        uint32_t write_now = (valid_bytes > bytes_left) ? bytes_left : valid_bytes;

        if (write_now > 0) {
            uint32_t b_addr = BLOCK_B_START_ADDR + total_written_plain;

            // 擦除检查
            if ((b_addr & 0xFFF) == 0) {
                 W25Q16_SectorErase(b_addr);
            }

            // 写入
            status = W25Q16_WriteData(b_addr, g_MemReadbuffer + buf_start, write_now);
            if (status != W25Q_OK) return OTA_ERR_WRITE_FAILED;

            total_written_plain += write_now;
        }

        plain_global_cursor += read_len;
        total_read_enc += read_len;
    }

    LOG_DEBUG("Success! Decrypted %u bytes to B区.", total_written_plain);
    return OTA_OK;
}

/**
 * @brief  将内部Flash中的应用程序备份到外部Flash的A区
 * @note   该函数将内部Flash中的应用程序复制到外部Flash的A区，
 *         用于固件更新失败时的恢复
 * @param  fl_size: 固件大小（字节）
 * @retval OTA_Status_t: OTA操作状态
 *         - OTA_OK: 操作成功
 *         - OTA_ERR_SIZE_INVALID: 固件大小无效
 *         - OTA_ERR_WRITE_FAILED: 写入失败
 */
OTA_Status_t App_To_ExA(uint32_t fl_size)
{
    w25q_status_t status;  // W25Q16操作状态

    // 1. 检查固件大小是否有效
    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    // 2. 将内部Flash中的应用程序写入外部Flash的A区
    status = W25Q16_WriteData(BLOCK_A_START_ADDR,
        (uint8_t*)APP_START_ADDR, fl_size);
    if (status != W25Q_OK)
    {
        LOG_ERROR("Write failed at 0x%08lX", (unsigned long)BLOCK_A_START_ADDR);
        return OTA_ERR_WRITE_FAILED;
    }
    return OTA_OK;
}

/**
 * @brief  将外部Flash B区的固件写入内部Flash
 * @note   该函数执行以下操作：
 *         1. 擦除内部Flash的A区
 *         2. 从外部Flash B区读取数据
 *         3. 将数据写入内部Flash
 * @param  fl_size: 固件大小（字节）
 * @retval OTA_Status_t: OTA操作状态
 *         - OTA_OK: 操作成功
 *         - OTA_ERR_SIZE_INVALID: 固件大小无效
 *         - OTA_ERR_ERASE_FAILED: 擦除失败
 *         - OTA_ERR_READ_FAILED: 读取失败
 *         - OTA_ERR_WRITE_FAILED: 写入失败
 */
OTA_Status_t ExB_To_App(uint32_t fl_size)
{
    flash_status_t flash_status;  // 内部Flash操作状态
    w25q_status_t w25q_status;    // W25Q16操作状态
    uint32_t total_read_enc = 0;  // 已读取的字节数

    // 1. 检查固件大小是否有效
    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    // 2. 擦除内部Flash的A区
    flash_status = flash_parta_erase();
    if (flash_status != FLASH_OK)
    {
        LOG_ERROR("flash erase failed");
        return OTA_ERR_ERASE_FAILED;
    }

    // 3. 循环读取并写入数据
    while (total_read_enc < fl_size)
    {
        // 4.1 计算本次读取的长度（最大4096字节，且不超过剩余大小）
        uint32_t remain_enc = fl_size - total_read_enc;
        uint32_t read_len = (remain_enc > 4096) ? 4096 : remain_enc;

        // 4.2 从外部Flash的B区读取数据
        w25q_status = W25Q16_ReadData(BLOCK_B_START_ADDR+total_read_enc,
            g_MemReadbuffer, read_len);
        if (w25q_status != W25Q_OK)
        {
            LOG_ERROR("w25q read error");
            return OTA_ERR_READ_FAILED;
        }

        // 4.3 将数据写入内部Flash（按字写入，需要对齐）
        uint32_t write_words = read_len / 4;
        for (uint32_t i = 0; i < write_words; i++)
        {
            flash_status = flash_program_word(APP_START_ADDR+total_read_enc+i*4,
                    (uint32_t*)(g_MemReadbuffer+i*4), 1);
            if (flash_status != FLASH_OK)
            {
                LOG_ERROR("flash progarm error");
                return OTA_ERR_WRITE_FAILED;
            }
        }
        // 处理剩余字节（如果有）
        uint32_t remaining = read_len % 4;
        if (remaining > 0)
        {
            flash_status = flash_program_word(APP_START_ADDR+total_read_enc+write_words*4,
                    (uint32_t*)(g_MemReadbuffer+write_words*4), 1);
            if (flash_status != FLASH_OK)
            {
                LOG_ERROR("flash progarm error");
                return OTA_ERR_WRITE_FAILED;
            }
        }

        // 4.4 更新已读取的字节数
        total_read_enc += read_len;
    }
    return OTA_OK;
}

/**
 * @brief  将外部Flash A区的固件写入内部Flash
 * @note   该函数执行以下操作：
 *         1. 擦除内部Flash的A区
 *         2. 从外部Flash A区读取数据
 *         3. 将数据写入内部Flash
 *         该函数通常用于恢复备份的旧固件
 * @param  fl_size: 固件大小（字节）
 * @retval OTA_Status_t: OTA操作状态
 *         - OTA_OK: 操作成功
 *         - OTA_ERR_SIZE_INVALID: 固件大小无效
 *         - OTA_ERR_ERASE_FAILED: 擦除失败
 *         - OTA_ERR_READ_FAILED: 读取失败
 *         - OTA_ERR_WRITE_FAILED: 写入失败
 */
OTA_Status_t ExA_To_App(uint32_t fl_size)
{
    flash_status_t flash_status;  // 内部Flash操作状态
    w25q_status_t w25q_status;    // W25Q16操作状态
    uint32_t total_read_enc = 0;  // 已读取的字节数

    // 1. 检查固件大小是否有效
    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    // 2. 擦除内部Flash的A区
    flash_status = flash_parta_erase();
    if (flash_status != FLASH_OK)
    {
        LOG_ERROR("flash erase failed");
        return OTA_ERR_ERASE_FAILED;
    }

    // 3. 循环读取并写入数据（只读取有效数据，不读取padding）
    while (total_read_enc < fl_size)
    {
        // 3.1 计算本次读取的长度（最大4096字节，且不超过剩余大小）
        uint32_t remain_enc = fl_size - total_read_enc;
        uint32_t read_len = (remain_enc > 4096) ? 4096 : remain_enc;

        // 3.2 从外部Flash的A区读取数据
        w25q_status = W25Q16_ReadData(BLOCK_A_START_ADDR+total_read_enc,
            g_MemReadbuffer, read_len);
        if (w25q_status != W25Q_OK)
        {
            LOG_ERROR("w25q read error");
            return OTA_ERR_READ_FAILED;
        }

        // 3.3 将数据写入内部Flash（按字写入，需要对齐）
        uint32_t write_words = read_len / 4;
        for (uint32_t i = 0; i < write_words; i++)
        {
            flash_status = flash_program_word(APP_START_ADDR+total_read_enc+i*4,
                    (uint32_t*)(g_MemReadbuffer+i*4), 1);
            if (flash_status != FLASH_OK)
            {
                LOG_ERROR("flash progarm error");
                return OTA_ERR_WRITE_FAILED;
            }
        }
        // 处理剩余字节（如果有）
        uint32_t remaining = read_len % 4;
        if (remaining > 0)
        {
            flash_status = flash_program_word(APP_START_ADDR+total_read_enc+write_words*4,
                    (uint32_t*)(g_MemReadbuffer+write_words*4), 1);
            if (flash_status != FLASH_OK)
            {
                LOG_ERROR("flash progarm error");
                return OTA_ERR_WRITE_FAILED;
            }
        }

        // 3.4 更新已读取的字节数
        total_read_enc += read_len;
    }
    return OTA_OK;
}