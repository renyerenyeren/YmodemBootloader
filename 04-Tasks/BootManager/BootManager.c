//
// Created by redmiX on 2026/3/28.
//

//******************************** Includes *********************************//
#include "BootManager.h"
#include <stdint.h>

#include "at24c02_driver.h"
#include "stm32f4xx.h"
#include "main.h"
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
    LOG_DEBUG("addr地址：%lx\r\n", addr);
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

    AT24C_ReadOneByte(0x00, &ota_state);

    switch (ota_state)
    {
    case NO_APP_UPDATE:
        if (0)  // TODO：这里的判断应该是按键按下
        {

        }
    }

}

unsigned char IV[16]={0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32};
unsigned char Key[32]={0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,\
                       0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32,0x31,0X32};

int8_t ExA_To_ExB_AES(int32_t fl_size)
{
    uint8_t temp[16];
    uint16_t ReadTime = 0, ReadDataCount = 0;
    uint32_t AppSize = 0;
    uint16_t ReadMemorySize = 0;
    uint32_t ReadMemoryIndex = 0;
    uint8_t *pu8_IV_IN_OUT = IV;
    uint8_t *pu8_key256bit = Key;

    if (fl_size <= 0)
    {
        return -1;
    }



}