/**
 ******************************************************************************
 * @file      driver_sc7a20h_interface.c
 * @brief     driver sc7a20h interface source file (STM32 HAL 实现)
 * @author    LQ
 * @license   MIT
 *
 * LibDriver 接口层的本机实现，供 BSP/SC7A20H 驱动回调调用：
 *   - IIC  : I2C1（SDA=PA2 / SCL=PA3，见 User/Src/i2c.c），HAL 轮询方式
 *   - 日志 : sc7a20h_interface_debug_print -> printf -> USART1（见 User/Src/uart.c）
 *   - 延时 : HAL_Delay（SysTick）
 *
 * 注意：接口收到的 addr 是 7 位地址（SC7A20H_ADDRESS_LOW=0x18 / HIGH=0x19），
 *       HAL 需要 8 位地址，故左移 1 位后传入；子地址 reg 由驱动决定是否带
 *       bit7 自增标志（len>1 时置位），此处原样透传。
 ******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "driver_sc7a20h_interface.h"
#include "main.h"
#include "i2c.h"

#include <stdarg.h>
#include <stdio.h>

/* Private define ------------------------------------------------------------*/
#define SC7A20H_IIC_TIMEOUT_MS (100U) /*!< 单次 IIC 事务超时（ms） */
#define SC7A20H_LOG_BUF_LEN (256U)    /*!< 单条日志最大长度 */

/* Private macro -------------------------------------------------------------*/
/*! 7 位从机地址 -> HAL 用 8 位地址（R/W 位由 HAL 填充） */
#define SC7A20H_IIC_ADDR8(addr) ((uint16_t)(((uint16_t)(addr)) << 1))

/**
 * @addtogroup sc7a20h_interface_driver
 * @{
 */

/**
 * @brief interface iic bus init
 * @return status code
 *         - 0 success
 *         - 1 initialization failed
 * @note  main 里已 MX_I2C1_Init() 时状态为 READY，不会重复初始化；
 *        测试结束 iic_deinit 后状态回到 RESET，下次调用会重新初始化。
 */
uint8_t sc7a20h_interface_iic_init(void)
{
    if (HAL_I2C_GetState(&hi2c1) == HAL_I2C_STATE_RESET)
    {
        MX_I2C1_Init();
    }
    if (HAL_I2C_GetState(&hi2c1) != HAL_I2C_STATE_READY)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief interface iic bus deinit
 * @return status code
 *         - 0 success
 *         - 1 deinitialization failed
 * @note  HAL_I2C_DeInit 会把句柄状态置回 RESET 并关闭时钟/GPIO，
 *        由下一次 iic_init 重新拉起。
 */
uint8_t sc7a20h_interface_iic_deinit(void)
{
    if (HAL_I2C_DeInit(&hi2c1) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief      interface iic register write
 * @param[in]  addr 7-bit IIC device address
 * @param[in]  reg register sub-address
 * @param[in]  *buf pointer to write data
 * @param[in]  len write data length
 * @return     status code
 *             - 0 success
 *             - 1 write failed
 * @note       bit 7 of reg indicates auto-increment for burst transfers
 */
uint8_t sc7a20h_interface_iic_write(uint8_t addr, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (HAL_I2C_Mem_Write(&hi2c1, SC7A20H_IIC_ADDR8(addr), (uint16_t)reg,
                          I2C_MEMADD_SIZE_8BIT, buf, len,
                          SC7A20H_IIC_TIMEOUT_MS) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief      interface iic register read
 * @param[in]  addr 7-bit IIC device address
 * @param[in]  reg register sub-address
 * @param[out] *buf pointer to read data
 * @param[in]  len read data length
 * @return     status code
 *             - 0 success
 *             - 1 read failed
 * @note       driver sets bit 7 of reg for burst auto-increment
 */
uint8_t sc7a20h_interface_iic_read(uint8_t addr, uint8_t reg, uint8_t *buf, uint16_t len)
{
    if (HAL_I2C_Mem_Read(&hi2c1, SC7A20H_IIC_ADDR8(addr), (uint16_t)reg,
                         I2C_MEMADD_SIZE_8BIT, buf, len,
                         SC7A20H_IIC_TIMEOUT_MS) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief interface spi bus init
 * @return status code
 *         - 0 success
 *         - 1 initialization failed
 * @note  本工程 SC7A20H 走 IIC（CS 已在硬件上拉高），SPI 路径不实现
 */
uint8_t sc7a20h_interface_spi_init(void)
{
    return 1; /* 未实现：硬件上 SC7A20H 只接了 IIC */
}

/**
 * @brief interface spi bus deinit
 * @return status code
 *         - 0 success
 *         - 1 deinitialization failed
 * @note  none
 */
uint8_t sc7a20h_interface_spi_deinit(void)
{
    return 1; /* 未实现：硬件上 SC7A20H 只接了 IIC */
}

/**
 * @brief      interface spi register write
 * @param[in]  reg register address
 * @param[in]  *buf pointer to write data
 * @param[in]  len write data length
 * @return     status code
 *             - 0 success
 *             - 1 write failed
 * @note       build RW=0 and set MS=1 for multi-byte transfers
 */
uint8_t sc7a20h_interface_spi_write(uint8_t reg, uint8_t *buf, uint16_t len)
{
    (void)reg;
    (void)buf;
    (void)len;
    return 1; /* 未实现：硬件上 SC7A20H 只接了 IIC */
}

/**
 * @brief      interface spi register read
 * @param[in]  reg register address
 * @param[out] *buf pointer to read data
 * @param[in]  len read data length
 * @return     status code
 *             - 0 success
 *             - 1 read failed
 * @note       build RW=1 and set MS=1 for multi-byte transfers
 */
uint8_t sc7a20h_interface_spi_read(uint8_t reg, uint8_t *buf, uint16_t len)
{
    (void)reg;
    (void)buf;
    (void)len;
    return 1; /* 未实现：硬件上 SC7A20H 只接了 IIC */
}

/**
 * @brief     interface delay in milliseconds
 * @param[in] ms delay time
 * @return    none
 * @note      none
 */
void sc7a20h_interface_delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

/**
 * @brief      interface formatted debug output
 * @param[in]  *fmt format string
 * @return     none
 * @note       驱动日志以 "\n" 结尾，此处补 "\r" 以便串口终端对齐；
 *             走 libc stdout，最终由 uart.c 的 _write 发到 USART1。
 */
void sc7a20h_interface_debug_print(const char *const fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    (void)vprintf(fmt, args);
    va_end(args);
    // char buf[SC7A20H_LOG_BUF_LEN];
    // char out[SC7A20H_LOG_BUF_LEN + 16U]; /* \n -> \r\n 最多多出 16 字节 */
    // va_list args;
    // int n;
    // int i;
    // int j = 0;

    // va_start(args, fmt);
    // n = vsnprintf(buf, sizeof(buf), fmt, args);
    // va_end(args);
    // if (n <= 0)
    // {
    //     return;
    // }
    // if (n >= (int)sizeof(buf))
    // {
    //     n = (int)sizeof(buf) - 1;
    // }

    // for (i = 0; i < n; i++)
    // {
    //     if ((buf[i] == '\n') && ((i == 0) || (buf[i - 1] != '\r')) &&
    //         (j < (int)sizeof(out) - 2))
    //     {
    //         out[j++] = '\r';
    //     }
    //     if (j < (int)sizeof(out) - 1)
    //     {
    //         out[j++] = buf[i];
    //     }
    // }
    // out[j] = '\0';

    // (void)fputs(out, stdout);
    // (void)fflush(stdout);
}

/**
 * @brief     interface receive event callback
 * @param[in] type event identifier
 * @return    none
 * @note      中断尚未接入本工程，保留为空
 */
void sc7a20h_interface_receive_callback(uint16_t type)
{
    (void)type;
}

/** @} */
