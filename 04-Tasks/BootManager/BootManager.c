//
// Created by redmiX on 2026/3/28.
//

//******************************** Includes *********************************//
#include "BootManager.h"
#include <stdint.h>

#include "AES.h"
#include "at24c02_driver.h"
#include "internal_flash.h"
#include "stm32f4xx.h"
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

    // 复位GPIOH (仅使能时钟)
    LL_GPIO_DeInit(GPIOH);

    // 6. 关闭GPIO时钟
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOA);
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOB);
    LL_AHB1_GRP1_DisableClock(LL_AHB1_GRP1_PERIPH_GPIOH);
}

void JumpToApp(void)
{
    // 1. 获取应用程序栈顶指针（地址偏移0处）
    uint32_t app_stack_top = *(uint32_t *)(APP_START_ADDR);

    // 2. 打印调试信息，验证地址和栈顶值
    LOG_DEBUG("读取到的应用栈顶：%lx\r\n", app_stack_top);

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

void OTA_StateManager(void)
{
    uint8_t ota_state = NO_APP_UPDATE;
    uint32_t new_fl_size = 0;
    uint32_t old_fl_size = 0;
    OTA_Status_t ret;

    AT24C_ReadOneByte(EEPROM_OTA_STATE_ADDR, &ota_state);

    switch (ota_state)
    {
    case NO_APP_UPDATE:
        if (0)  // TODO：这里的判断应该是如果没有按键按下
        {
            JumpToApp();
        }

        new_fl_size = Ymodem_Receive(BLOCK_A_START_ADDR, MAX_APP_SIZE);
        ret = ExA_To_ExB_AES(new_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        AT24C_ReadBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        ret = App_To_ExA(old_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("app back up error");
            JumpToApp();
        }

        ExB_To_App(new_fl_size);
        JumpToApp();

        // 启动back up
        ExA_To_App(old_fl_size);
        JumpToApp();

        break;

    case APP_DOWNLOADING:
        LOG_ERROR("Boot dowload failed");
        JumpToApp();

        new_fl_size = Ymodem_Receive(BLOCK_A_START_ADDR, MAX_APP_SIZE);
        ret = ExA_To_ExB_AES(new_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        ExB_To_App(new_fl_size);
        JumpToApp();

        break;

    case APP_DOWNLOAD_COMPLETE:
        AT24C_ReadBytes(EEPROM_NEW_APP_SIZE_ADDR, (uint8_t *)&new_fl_size, 4);
        ret = ExA_To_ExB_AES(new_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("Boot dowload failed");
            JumpToApp();
        }

        AT24C_ReadBytes(EEPROM_CURR_APP_SIZE_ADDR, (uint8_t *)&old_fl_size, 4);
        ret = App_To_ExA(old_fl_size);
        if (ret != OTA_OK)
        {
            LOG_ERROR("app back up error");
            JumpToApp();
        }

        ExB_To_App(new_fl_size);
        JumpToApp();

        // 启动back up
        ExA_To_App(old_fl_size);
        JumpToApp();

        break;
    }

}

OTA_Status_t ExA_To_ExB_AES(uint32_t fl_size)
{
    uint32_t AppSize = 0;
    uint32_t total_read_enc = 0;   // 已读取的密文字节数
    uint32_t total_written = 0;    // 已写入B区的明文字节数

    w25q_status_t status;

    uint8_t *pu8_IV_IN_OUT = IV;
    uint8_t *pu8_key256bit = Key;

    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    status = W25Q16_ReadData(BLOCK_A_START_ADDR,
        (uint8_t*)&AppSize, sizeof(AppSize));
    if (status != W25Q_OK || AppSize != fl_size)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    uint32_t enc_total = (AppSize + 15) / 16 * 16;
    while (total_read_enc < enc_total)
    {
        uint32_t remain_enc = enc_total - total_read_enc;
        uint32_t read_len = (remain_enc > 4096) ? 4096 : remain_enc;

        status = W25Q16_ReadData(BLOCK_A_START_ADDR+4+total_read_enc,
            g_MemReadbuffer, read_len);
        if (status != W25Q_OK)
        {
            LOG_ERROR("w25q read error");
            return OTA_ERR_READ_FAILED;
        }

        for (uint32_t i = 0; i < read_len; i += 16)
        {
            Aes_IV_key256bit_Decode(pu8_IV_IN_OUT,
                g_MemReadbuffer + i, pu8_key256bit);
        }

        // 计算本次应写入B区的明文字节数（注意最后一次可能包含填充）
        uint32_t write_len = read_len;
        if (total_read_enc + read_len > AppSize) {
            write_len = AppSize - total_read_enc;   // 去除填充
        }

        // 扇区擦除（修正优先级）
        uint32_t b_addr = BLOCK_B_START_ADDR + total_written;
        if ((b_addr & 0xFFF) == 0) {   // 4KB对齐
            W25Q16_SectorErase(b_addr);
        }

        // 写入B区（只写入有效明文）
        status = W25Q16_WriteData(b_addr, g_MemReadbuffer, write_len);
        if (status != W25Q_OK) {
            LOG_ERROR("Write failed at 0x%08X", b_addr);
            return OTA_ERR_WRITE_FAILED;
        }

        total_read_enc += read_len;
        total_written += write_len;
    }
    return OTA_OK;
}

OTA_Status_t App_To_ExA(uint32_t fl_size)
{
    w25q_status_t status;

    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    status = W25Q16_WriteData(BLOCK_A_START_ADDR,
        (uint8_t*)APP_START_ADDR, fl_size);
    if (status != W25Q_OK)
    {
        LOG_ERROR("Write failed at 0x%08X", BLOCK_A_START_ADDR);
        return OTA_ERR_WRITE_FAILED;
    }
    return OTA_OK;
}

OTA_Status_t ExB_To_App(uint32_t fl_size)
{
    flash_status_t flash_status;
    w25q_status_t w25q_status;
    uint32_t total_read_enc = 0;

    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    flash_status = flash_parta_erase();
    if (flash_status != FLASH_OK)
    {
        LOG_ERROR("flash erase failed");
        return OTA_ERR_ERASE_FAILED;
    }

    uint32_t enc_total = (fl_size + 3) / 4 * 4;
    while (total_read_enc < enc_total)
    {
        uint32_t remain_enc = enc_total - total_read_enc;
        uint32_t read_len = (remain_enc > 4096) ? 4096 : remain_enc;
        w25q_status = W25Q16_ReadData(BLOCK_B_START_ADDR+total_read_enc,
            g_MemReadbuffer, read_len);
        if (w25q_status != W25Q_OK)
        {
            LOG_ERROR("w25q read error");
            return OTA_ERR_READ_FAILED;
        }
        flash_status = flash_program_word(APP_START_ADDR+total_read_enc,
                (uint32_t*)(g_MemReadbuffer), read_len/4);
        if (flash_status != FLASH_OK)
        {
            LOG_ERROR("flash progarm error");
            return OTA_ERR_WRITE_FAILED;
        }
        total_read_enc += read_len;
    }
    return OTA_OK;
}

OTA_Status_t ExA_To_App(uint32_t fl_size)
{
    flash_status_t flash_status;
    w25q_status_t w25q_status;
    uint32_t total_read_enc = 0;

    if (fl_size == 0 || fl_size >  MAX_APP_SIZE-1)
    {
        LOG_ERROR("fl_size error");
        return OTA_ERR_SIZE_INVALID;
    }

    flash_status = flash_parta_erase();
    if (flash_status != FLASH_OK)
    {
        LOG_ERROR("flash erase failed");
        return OTA_ERR_ERASE_FAILED;
    }

    uint32_t enc_total = (fl_size + 3) / 4 * 4;
    while (total_read_enc < enc_total)
    {
        uint32_t remain_enc = enc_total - total_read_enc;
        uint32_t read_len = (remain_enc > 4096) ? 4096 : remain_enc;
        w25q_status = W25Q16_ReadData(BLOCK_A_START_ADDR+total_read_enc,
            g_MemReadbuffer, read_len);
        if (w25q_status != W25Q_OK)
        {
            LOG_ERROR("w25q read error");
            return OTA_ERR_READ_FAILED;
        }
        flash_status = flash_program_word(APP_START_ADDR+total_read_enc,
                (uint32_t*)(g_MemReadbuffer), read_len/4);
        if (flash_status != FLASH_OK)
        {
            LOG_ERROR("flash progarm error");
            return OTA_ERR_WRITE_FAILED;
        }
        total_read_enc += read_len;
    }
    return OTA_OK;
}