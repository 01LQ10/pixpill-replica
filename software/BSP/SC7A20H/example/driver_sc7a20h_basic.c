/**
 * @file      driver_sc7a20h_basic.c
 * @brief     driver sc7a20h basic example source file
 * @version   1.1.0
 * @author    LQ
 * @date      2026-10-05
 * @license   MIT
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author  <th>Description
 * <tr><td>2026/10/05  <td>1.0.0    <td>LQ      <td>first upload
 * <tr><td>2026/10/18  <td>1.1.0    <td>LQ      <td>basic_read 上抛 4=无新样本（ZYXDA 未到，总线健康）且不打日志：
 *                                                    液体模式帧间小于 ODR 周期（100Hz=10ms）时的正常等待
 *                                                    不得被上层计成读失败
 * </table>
 */

#include "driver_sc7a20h_basic.h"
#include "driver_sc7a20h_interface.h"

static sc7a20h_handle_t gs_handle; /**< sc7a20h handle */

/**
 * @addtogroup sc7a20h_example_driver
 * @{
 */

/**
 * @brief      initialize basic example
 * @param[in]  interface bus interface
 * @param[in]  address IIC address selection
 * @return     status code
 *             - 0 success
 *             - 1 initialization failed
 * @note       bind platform interface functions before use
 */
uint8_t sc7a20h_basic_init(sc7a20h_interface_t interface, sc7a20h_address_t address)
{
    uint8_t res;

    DRIVER_SC7A20H_LINK_INIT(&gs_handle, sc7a20h_handle_t); /* initialize handle */
    DRIVER_SC7A20H_LINK_IIC_INIT(&gs_handle, sc7a20h_interface_iic_init);
    DRIVER_SC7A20H_LINK_IIC_DEINIT(&gs_handle, sc7a20h_interface_iic_deinit);
    DRIVER_SC7A20H_LINK_IIC_WRITE(&gs_handle, sc7a20h_interface_iic_write);
    DRIVER_SC7A20H_LINK_IIC_READ(&gs_handle, sc7a20h_interface_iic_read);
    DRIVER_SC7A20H_LINK_SPI_INIT(&gs_handle, sc7a20h_interface_spi_init);
    DRIVER_SC7A20H_LINK_SPI_DEINIT(&gs_handle, sc7a20h_interface_spi_deinit);
    DRIVER_SC7A20H_LINK_SPI_WRITE(&gs_handle, sc7a20h_interface_spi_write);
    DRIVER_SC7A20H_LINK_SPI_READ(&gs_handle, sc7a20h_interface_spi_read);
    DRIVER_SC7A20H_LINK_DELAY_MS(&gs_handle, sc7a20h_interface_delay_ms);
    DRIVER_SC7A20H_LINK_DEBUG_PRINT(&gs_handle, sc7a20h_interface_debug_print);
    res = sc7a20h_set_interface(&gs_handle, interface); /* select bus */
    if (res == 0U)
    {
        res = sc7a20h_set_addr_pin(&gs_handle, address); /* select address */
    }
    if (res == 0U)
    {
        res = sc7a20h_init(&gs_handle); /* initialize sensor */
    }
    if (res != 0U)
    {
        sc7a20h_interface_debug_print("sc7a20h: basic init failed.\n"); /* init failed */
        return 1; /* return error */
    }
    res = sc7a20h_set_scale(&gs_handle, SC7A20H_BASIC_DEFAULT_SCALE); /* set scale */
    if (res == 0U)
    {
        res = sc7a20h_start_continuous_read(&gs_handle, SC7A20H_BASIC_DEFAULT_ODR); /* start acquisition */
    }
    if (res != 0U)
    {
        sc7a20h_interface_debug_print("sc7a20h: basic configuration failed.\n"); /* configuration failed */
        (void)sc7a20h_deinit(&gs_handle); /* rollback sensor */
        return 1; /* return error */
    }

    return 0; /* success return 0 */
}

/**
 * @brief      read basic acceleration sample
 * @param[out] *data pointer to acceleration data
 * @return     status code
 *             - 0 success
 *             - 1 sample read failed
 *             - 2 data pointer is invalid
 *             - 4 no new sample ready（ZYXDA 未置位：ODR 周期未到，总线健康）
 * @note       4 不是故障：帧间隔 < ODR 周期（默认 100Hz=10ms）时的正常等待，
 *             原样上抛由调用方按“无新样本”处理，不打日志、不计失败
 */
uint8_t sc7a20h_basic_read(sc7a20h_data_t *data)
{
    uint8_t res;

    if (data == NULL)
    {
        return 2; /* return error */
    }
    res = sc7a20h_read(&gs_handle, data); /* read acceleration */
    if (res == 4U)
    {
        return 4; /* no new sample ready（非故障，不上报日志） */
    }
    if (res != 0U)
    {
        sc7a20h_interface_debug_print("sc7a20h: basic read failed.[%u]\n",res); /* read failed */
        return 1; /* return error */
    }

    return 0; /* success return 0 */
}

/**
 * @brief      deinitialize basic example
 * @return     status code
 *             - 0 success
 *             - 1 deinitialization failed
 * @note       stops acquisition before closing the bus
 */
uint8_t sc7a20h_basic_deinit(void)
{
    uint8_t res;

    res = sc7a20h_stop_continuous_read(&gs_handle); /* stop acquisition */
    if (res != 0U)
    {
        sc7a20h_interface_debug_print("sc7a20h: basic stop failed.\n"); /* stop failed */
        (void)sc7a20h_deinit(&gs_handle); /* close bus */
        return 1; /* return error */
    }
    res = sc7a20h_deinit(&gs_handle); /* close bus */
    if (res != 0U)
    {
        sc7a20h_interface_debug_print("sc7a20h: basic deinit failed.\n"); /* deinit failed */
        return 1; /* return error */
    }

    return 0; /* success return 0 */
}

/** @} */
