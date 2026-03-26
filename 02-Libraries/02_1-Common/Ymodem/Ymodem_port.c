//
// Created by capting on 2025/12/23.
//

#include "Ymodem.h"
#include "stdint.h"
#include "main.h"
#include "usart.h"
#include "Flash.h"
#include "W24Q64xxx_driver.h"

// 外部Flash句柄（在Flash.c中定义）
extern BSP_W24Q64xx_Handle_t W24Q64xx_Handle;

/**
 * @brief  通过UART发送单个字节
 * @param  byte: 要发送的字节数据
 * @retval 0: 成功, 1: 失败
 */
uint8_t uart_send_8bit(uint8_t byte) {
    // 等待发送寄存器为空
    while (!LL_USART_IsActiveFlag_TXE(USART1)) {
        // 等待
    }
    
    // 发送数据
    LL_USART_TransmitData8(USART1, byte);
    
    // 等待发送完成
    while (!LL_USART_IsActiveFlag_TXE(USART1)) {
        // 等待
    }
    
    return 0;  // 成功
}

/**
 * @brief  通过UART接收单个字节（带超时）
 * @param  receive_data: 接收数据存储指针
 * @param  timeout: 超时时间（毫秒）
 * @retval 0: 成功, 1: 超时失败
 */
uint8_t uart_receive_8bit(uint8_t *receive_data, uint32_t timeout) {
    // 参数检查
    if (receive_data == NULL)
    {
        return 1; // 参数错误，返回超时失败
    }

    uint32_t start_time = HAL_GetTick();
    uint8_t ret = 1; // 默认超时失败

    // 清除可能存在的错误标志
    if (LL_USART_IsActiveFlag_PE(USART1) ||
        LL_USART_IsActiveFlag_FE(USART1) ||
        LL_USART_IsActiveFlag_NE(USART1) ||
        LL_USART_IsActiveFlag_ORE(USART1))
    {
        LL_USART_ClearFlag_PE(USART1);
        LL_USART_ClearFlag_FE(USART1);
        LL_USART_ClearFlag_NE(USART1);
        LL_USART_ClearFlag_ORE(USART1);
    }

    // 轮询等待接收数据或超时
    while (1)
    {
        // 检查是否接收到数据
        if (LL_USART_IsActiveFlag_RXNE(USART1))
        {
            // 读取8位接收数据
            *receive_data = LL_USART_ReceiveData8(USART1);
            // 清除RXNE标志
            // LL_USART_ClearFlag_RXNE(USART1);
            ret = 0; // 接收成功
            break;
        }

        // 检查是否超时
        if ((HAL_GetTick() - start_time) >= timeout)
        {
            ret = 1; // 超时失败
            break;
        }

        // 可选：添加短暂延时，降低CPU占用率
        // for(uint32_t i=0; i<100; i++);
    }

    return ret;
}

/**
 * @brief  写入数据到外部Flash
 * @param  page_buffer: 要写入的数据缓冲区指针
 * @param  flash_addr: Flash写入地址
 * @param  buffer_size: 写入数据大小
 * @retval 0: 成功, 1: 失败
 */
uint8_t Flash_write(uint8_t *page_buffer, uint32_t flash_addr, uint32_t buffer_size) {
    flash_status_t status;
    
    // 参数检查
    if (page_buffer == NULL || buffer_size == 0) {
        return 1;
    }
    
    // 调用W25Qx驱动写入函数
    status = W25Qx_Write(W24Q64xx_Handle, page_buffer, flash_addr, buffer_size);
    
    // 返回结果：FLASH_OK(0)转换为成功(0)，其他错误转换为失败(1)
    return (status == FLASH_OK) ? 0 : 1;
}

