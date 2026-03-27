//
// Created by redmiX on 2025/12/23.
//

//******************************** Includes *********************************//
#include "uart_prc.h"
#include "usart.h"
#include "stm32f4xx_ll_dma.h"
#include <stdio.h>
//******************************** Includes *********************************//
//---------------------------------------------------------------------------//
//******************************** Defines **********************************//
#ifdef  LOG_TAG
#undef  LOG_TAG
#define LOG_TAG       "UART_PRC"
#else
#define LOG_TAG       "UART_PRC"
#endif
//******************************** Defines **********************************//
//---------------------------------------------------------------------------//
//******************************** Macros ***********************************//
#define PRC_DEBUG
#if defined(PRC_DEBUG) && defined(MYDEBUG)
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
static void dma_rx_restart(uint8_t *buf_addr, uint16_t buf_size);
//******************************** 函数声明   *********************************//
//---------------------------------------------------------------------------//
//******************************** Variables ********************************//
/** 缓冲区A数据存储 */
static uint8_t uart_rx_buf_a[UART_RX_BUF_SIZE];
/** 缓冲区B数据存储 */
static uint8_t uart_rx_buf_b[UART_RX_BUF_SIZE];

/**
 * @brief UART1接收控制块
 */
static uart_rx_ctrl_t uart1_rx_ctrl = {
    .buf = {
        [0] = { .buf = uart_rx_buf_a, .len = 0, .state = UART_BUF_IDLE },
        [1] = { .buf = uart_rx_buf_b, .len = 0, .state = UART_BUF_IDLE },
    },
    .buf_size   = UART_RX_BUF_SIZE,
    .active_idx = 0,
};
//******************************** Variables ********************************//
//---------------------------------------------------------------------------//
//******************************** Functions ********************************//
/**
 * @brief 重新配置并启动DMA接收流
 * 禁用当前DMA流，清除所有中断标志，设置目标缓冲区地址和传输长度，最后重新使能流。
 * @param[in] buf_addr DMA写入的目标缓冲区地址
 * @param[in] buf_size DMA传输长度（字节）
 */
static void dma_rx_restart(uint8_t *buf_addr, uint16_t buf_size)
{
    // 1. 禁用DMA流
    LL_DMA_DisableStream(DMA2, LL_DMA_STREAM_2);
    // 2. 等待DMA流禁用完成
    while (LL_DMA_IsEnabledStream(DMA2, LL_DMA_STREAM_2));

    // 3. 清除所有中断标志
    LL_DMA_ClearFlag_TC2(DMA2);
    LL_DMA_ClearFlag_HT2(DMA2);
    LL_DMA_ClearFlag_TE2(DMA2);
    LL_DMA_ClearFlag_DME2(DMA2);
    LL_DMA_ClearFlag_FE2(DMA2);

    // 4. 重新配置DMA传输
    LL_DMA_ConfigAddresses(DMA2, LL_DMA_STREAM_2,
        (uint32_t)&UART_HDL->DR,
        (uint32_t)buf_addr,
        LL_DMA_DIRECTION_PERIPH_TO_MEMORY);
    LL_DMA_SetDataLength(DMA2, LL_DMA_STREAM_2, buf_size);

    // 6. 启动DMA流
    LL_DMA_EnableStream(DMA2, LL_DMA_STREAM_2);
}

/**
 * @brief 初始化UART1的DMA接收功能
 * 重置双缓冲区状态，禁用DMA传输中断，启动DMA指向缓冲区0，并使能UART的DMA接收请求和空闲中断。
 */
void uart1_rx_start(void)
{
    // 1. 重置控制块
    uart1_rx_ctrl.buf[0].state = UART_BUF_IDLE;
    uart1_rx_ctrl.buf[0].len   = 0;
    uart1_rx_ctrl.buf[1].state = UART_BUF_IDLE;
    uart1_rx_ctrl.buf[1].len   = 0;
    uart1_rx_ctrl.active_idx   = 0;

    // 2. 禁用不需要的DMA传输中断
    LL_DMA_DisableIT_HT(DMA2, LL_DMA_STREAM_2);  // 禁用半传输中断
    LL_DMA_DisableIT_TC(DMA2, LL_DMA_STREAM_2);  // 禁用全传输中断

    // 3. 配置并启动DMA，写入buf[0]
    dma_rx_restart(uart1_rx_ctrl.buf[0].buf, uart1_rx_ctrl.buf_size);

    // 4. 使能USART的DMA接收请求
    LL_USART_EnableDMAReq_RX(UART_HDL);

    // 5. 使能USART1的空闲中断
    LL_USART_EnableIT_IDLE(UART_HDL);
}

/**
 * @brief USART1空闲中断处理函数
 * 清除空闲中断标志，计算实际接收字节数，将当前活动缓冲区标记为FULL，若另一个缓冲区空闲则切换并重启DMA，
 * 否则表示数据溢出并记录错误。
 */
void uart1_rx_idle_irq_handler(void)
{
    uint8_t  idle_idx;

    // 1. 清除空闲中断标志
    LL_USART_ClearFlag_IDLE(UART_HDL);

    // 2. 获取DMA剩余计数，计算实际接收的字节数
    uint32_t dma_counter = LL_DMA_GetDataLength(DMA2, LL_DMA_STREAM_2);
    uint16_t recv_len = uart1_rx_ctrl.buf_size - (uint16_t)dma_counter;

    // 3. 无效数据（长度为0），直接重启DMA
    if (recv_len == 0)
    {
        dma_rx_restart(uart1_rx_ctrl.buf[uart1_rx_ctrl.active_idx].buf,
                       uart1_rx_ctrl.buf_size);
        return;
    }

    // 4. 记录有效数据长度，将当前DMA目标标记为FULL
    uart1_rx_ctrl.buf[uart1_rx_ctrl.active_idx].len   = recv_len;
    uart1_rx_ctrl.buf[uart1_rx_ctrl.active_idx].state = UART_BUF_FULL;
    LOG_DEBUG("buf[%d] FULL, len=%d", uart1_rx_ctrl.active_idx, recv_len);

    // 5. 计算另一个缓冲区的索引
    idle_idx = 1- uart1_rx_ctrl.active_idx;

    // 6. 检查另一个缓冲区是否可用
    if (uart1_rx_ctrl.buf[idle_idx].state != UART_BUF_IDLE)
    {
        // 两个缓冲区都为FULL（应用层处理过慢），无法切换
        LOG_ERROR("Both buffers FULL, data lost");
        return;
    }

    // 7. 切换active_idx并重启DMA
    uart1_rx_ctrl.active_idx = idle_idx;
    dma_rx_restart(uart1_rx_ctrl.buf[idle_idx].buf, uart1_rx_ctrl.buf_size);
}

/**
 * @brief 获取一个已接收完成的缓冲区
 * 返回第一个状态为FULL的缓冲区指针，若没有则返回NULL。
 * @return uart_buf_t* 指向已满缓冲区的指针，若无数据则返回NULL
 */
uart_buf_t *uart1_rx_get_read_buf(void)
{
    if (uart1_rx_ctrl.buf[0].state == UART_BUF_FULL)
    {
        return &uart1_rx_ctrl.buf[0];
    }
    if (uart1_rx_ctrl.buf[1].state == UART_BUF_FULL)
    {
        return &uart1_rx_ctrl.buf[1];
    }
    return NULL;
}

/**
 * @brief 释放当前已读取的缓冲区
 * 将状态为FULL的缓冲区重置为IDLE并清零长度，使其可被DMA重新使用。
 */
void uart1_rx_release_read_buf(void)
{
    if (uart1_rx_ctrl.buf[0].state == UART_BUF_FULL)
    {
        uart1_rx_ctrl.buf[0].state = UART_BUF_IDLE;
        uart1_rx_ctrl.buf[0].len   = 0;
    }
    else if (uart1_rx_ctrl.buf[1].state == UART_BUF_FULL)
    {
        uart1_rx_ctrl.buf[1].state = UART_BUF_IDLE;
        uart1_rx_ctrl.buf[1].len   = 0;
    }
}

//******************************** Printf重定向 ********************************//

// 编译器兼容性宏定义：适配GCC与其他编译器（如MDK-ARM的ARMCC）
#ifdef __GNUC__
#define PUTCHAR_PROTOTYPE int __io_putchar(int ch)
#else
#define PUTCHAR_PROTOTYPE int fputc(int ch, FILE *f)
#endif

/**
 * @brief  重定向C标准库printf函数到UART_HDL
 *         使用LL库轮询方式发送单个字符，实现串口打印调试
 */
PUTCHAR_PROTOTYPE
{
    // 1. 等待发送缓冲区为空（TXE标志置位）
    while (!LL_USART_IsActiveFlag_TXE(UART_HDL));

    // 2. 写入数据到发送数据寄存器（触发发送）
    LL_USART_TransmitData8(UART_HDL, (uint8_t)ch);

    // 3. 等待发送完成（TC标志置位）
    while (!LL_USART_IsActiveFlag_TC(UART_HDL));

    return ch;
}

//---------------------------------------------------------------------------
//******************************** 测试函数 ********************************//
#if defined(PRC_DEBUG) && defined(MYDEBUG)
/**
 * @brief UART DMA双缓冲回环测试
 *
 * 测试方法：
 *   1. 在main.c中调用此函数进入测试模式
 *   2. 打开串口助手 (115200, 8N1)
 *   3. 发送任意数据，会回显并打印帧信息
 *   4. 验证要点：
 *      - 连续多次发送，每次都能正确接收和回发
 *      - 发送1029字节满帧，验证DMA切换正常
 *      - 快速连续发两帧，验证AB交替切换
 *      - 发送超长帧(>1029)，会丢弃多余数据并继续工作
 */
void uart1_rx_echo_test(void)
{
    uart_buf_t *frame;
    uint16_t i;

    printf("\r\n=== UART DMA Dual-Buffer Echo Test ===\r\n");
    printf("Send any data, it will be echoed back.\r\n");
    printf("Buf size: %d bytes\r\n\r\n", UART_RX_BUF_SIZE);

    while (1)
    {
        frame = uart1_rx_get_read_buf();

        if (frame != NULL)
        {
            // 打印帧信息
            printf("[RX] len=%d\r\n", frame->len);

            // 打印前16字节hex（方便验证数据正确性）
            printf("[HEX] ");
            uint16_t dump_len = (frame->len < 16) ? frame->len : 16;
            for (i = 0; i < dump_len; i++)
            {
                printf("%02X ", frame->buf[i]);
            }
            if (frame->len > 16)
            {
                printf("... (%d bytes total)", frame->len);
            }
            printf("\r\n");

            // 回发接收到的数据（echo）
            for (i = 0; i < frame->len; i++)
            {
                while (!LL_USART_IsActiveFlag_TXE(UART_HDL));
                LL_USART_TransmitData8(UART_HDL, frame->buf[i]);
            }
            while (!LL_USART_IsActiveFlag_TC(UART_HDL));

            printf("[TX] echo %d bytes done\r\n\r\n", frame->len);

            // 释放缓冲区
            uart1_rx_release_read_buf();
        }
    }
}
#endif