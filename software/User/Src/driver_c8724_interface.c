/**
 ******************************************************************************
 * @file      driver_c8724_interface.c
 * @brief     driver c8724 interface source file (STM32 HAL 实现)
 * @author    LQ
 * @license   MIT
 *
 * LibDriver 接口层的本机实现，供 BSP/C8724 驱动回调调用：
 *   - SPI  : SPI2（SCK=PA0 / MOSI=PA4，见 User/Src/spi.c），模式 0、MSB first、
 *            约 6 MHz（C8724 上限 20 MHz、DIN 上升沿采样、无 CS 引脚，
 *            帧由 0x5A 0xFF 帧头 + 校验码定界，因此这里绝不操作任何片选）。
 *   - 日志 : c8724_interface_debug_print -> printf -> USART1（见 User/Src/uart.c）
 *
 * 注意：芯片为只写（无 MISO），驱动不发读命令，故这里只实现单向发送。
 ******************************************************************************
 */

/* Includes ------------------------------------------------------------------*/
#include "driver_c8724_interface.h"
#include "main.h"
#include "spi.h"

#include <stdarg.h>
#include <stdio.h>

/* Private define ------------------------------------------------------------*/
#define C8724_SPI_TIMEOUT_MS (100U) /*!< 单次 SPI 发送超时（ms） */
#define C8724_LOG_BUF_LEN (256U)    /*!< 单条日志最大长度 */

/**
 * @addtogroup c8724_interface_driver
 * @{
 */

/**
 * @brief interface SPI bus initialization
 * @return status code
 *         - 0 success
 *         - 1 initialization failed
 * @note  main 里已 MX_SPI2_Init() 时状态为 READY，不会重复初始化；
 *        测试结束 spi_deinit 后状态回到 RESET，下次调用会重新初始化。
 */
uint8_t c8724_interface_spi_init(void)
{
    if (HAL_SPI_GetState(&hspi2) == HAL_SPI_STATE_RESET)
    {
        MX_SPI2_Init();
    }
    if (HAL_SPI_GetState(&hspi2) != HAL_SPI_STATE_READY)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief interface SPI bus deinit
 * @return status code
 *         - 0 success
 *         - 1 deinitialization failed
 * @note  HAL_SPI_DeInit 会把句柄状态置回 RESET 并关闭时钟/GPIO，
 *        由下一次 spi_init 重新拉起。
 */
uint8_t c8724_interface_spi_deinit(void)
{
    if (HAL_SPI_DeInit(&hspi2) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief      interface SPI bus write command
 * @param[in]  *buf pointer to a data buffer
 * @param[in]  len data length
 * @return     status code
 *             - 0 success
 *             - 1 write failed
 * @note       C8724 只写不读；无 CS，帧边界由驱动的帧头/校验码保证，
 *             这里原样连续发完即可，字节之间不能插入延时。
 */
uint8_t c8724_interface_spi_write_cmd(const uint8_t *buf, uint16_t len)
{
    if (HAL_SPI_Transmit(&hspi2, (uint8_t *)buf, len,
                         C8724_SPI_TIMEOUT_MS) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

/**
 * @brief     interface delay in milliseconds
 * @param[in] ms delay time
 * @return    none
 * @note      none
 */
void c8724_interface_delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

/**
 * @brief      interface formatted debug output
 * @param[in]  *fmt format string
 * @return     none
 * @note       日志以 "\n" 结尾，此处补 "\r" 以便串口终端对齐；
 *             走 libc stdout，最终由 uart.c 的 _write 发到 USART1。
 *             c8724_info 用到 %0.1f，链接需加 -u _printf_float。
 */
void c8724_interface_debug_print(const char *const fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    (void)vprintf(fmt, args);
    va_end(args);
    // char buf[C8724_LOG_BUF_LEN];
    // char out[C8724_LOG_BUF_LEN + 16U]; /* \n -> \r\n 最多多出 16 字节 */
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

/** @} */
