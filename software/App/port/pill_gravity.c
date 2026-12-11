/**
 * @file      pill_gravity.c
 * @brief     重力向量适配层源文件（SC7A20H → 网格坐标系）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P2 落地：I2C 读取、轴映射/符号配置点、死区、×16384 等效换算
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>修复读失败后无法自动恢复：init 先 deinit 旧句柄（否则驱动
 *                                                    inited!=0 拒绝重初始化）；update 上抛 2=无新样本（非故障）
 * </table>
 */

/*
 * pill_gravity.c — L2 硬件适配层（系统唯一 IMU 出口）
 *
 * 依赖收口（规则 R4）：SC7A20H 头文件只在本文件 include。
 * 换算链：raw(±2G, 1000 LSB/g，见 driver_sc7a20h 的 sensitivity 换算)
 *   → g（÷1000）→ 轴映射/符号 → ±0.03g 死区 → gx/gy
 *   → sx/sy = g×16384（BMA530 2G 等效 LSB，ADR-A6）→ 夹取 ±32767 防 int16 溢出。
 * 轴向/符号/背对背取反只改本文件顶部的 PILL_GRAV_X/Y_SRC/SIGN 四个宏，
 * P2 上机串口核对定向后固化（PILL_GRAVITY_DEBUG=1 打印观测值）。
 */
#include "pill_gravity.h"
#include "pill_config.h"
#include "driver_sc7a20h_basic.h" /* SC7A20H 依赖仅存在于本文件（R4） */
#include <stdio.h>
#if PILL_DEBUG_LOG && PILL_GRAVITY_DEBUG
#include "main.h" /* HAL_GetTick：仅调试打印限速用（L2 允许碰 HAL） */
#endif

/* ===================== 轴映射配置点（P2 真机定向核对，全工程唯一） =====================
 * 初始假设 = 原版 BMA530 背装映射的移植（原版：gx = -ay、gy = +ax），
 * SC7A20H 在本板的实际方向未验证 —— 上机后用 PILL_GRAVITY_DEBUG=1 打印，
 * 倾斜方向与画面不符时只改这四个宏。
 * SRC：0 = 加速度计 X 轴，1 = Y 轴，2 = Z 轴；SIGN：+1 / -1。
 */
#define PILL_GRAV_X_SRC   0
#define PILL_GRAV_X_SIGN  (-1)
#define PILL_GRAV_Y_SRC   1
#define PILL_GRAV_Y_SIGN  (-1)

#define PILL_GRAV_RAW_PER_G  1000.0f /**< ±2G 量程灵敏度 1mg/LSB（driver_sc7a20h 换算表） */
#define PILL_GRAV_DEADZONE   0.03f    /**< 死区 ±0.03g（与原版一致） */
#define PILL_GRAV_BMA_SCALE  16384.0f /**< BMA530 2G 等效：g × 16384（ADR-A6） */

#if PILL_DEBUG_LOG && PILL_GRAVITY_DEBUG
static uint32_t s_dbg_last_ms = 0u; /**< 调试打印限速：上次打印时刻 */
#endif

static uint8_t s_alive = 0u; /**< 基础驱动句柄是否处于已初始化态（init 成功置 1） */

/**
 * @brief      初始化 SC7A20H（I2C、2G 量程、100Hz ODR）
 * @param      无
 * @return     0 成功；1 失败
 * @note 板上 SDO→3V0 → 器件应答 0x19（ADDRESS_HIGH）；失败时回退试 0x18。
 *       I2C 外设由 interface 层按需自初始化，无需 main 预先 MX_I2C1_Init。
 *       重试路径必须先释放旧句柄：sc7a20h_init 对 inited!=0 直接拒绝，
 *       读失败后不 deinit 就重 init 会永远失败（2026-10-18 修复）。
 */
uint8_t pill_gravity_init(void)
{
    if (s_alive != 0u)
    {
        (void)sc7a20h_basic_deinit(); /* 释放旧句柄（失败路径驱动内部已回滚，忽略返回值） */
        s_alive = 0u;
    }
    if (sc7a20h_basic_init(SC7A20H_INTERFACE_IIC, SC7A20H_ADDRESS_HIGH) == 0u)
    {
        s_alive = 1u;
        return 0;
    }
    if (sc7a20h_basic_init(SC7A20H_INTERFACE_IIC, SC7A20H_ADDRESS_LOW) == 0u)
    {
        s_alive = 1u;
        return 0;
    }
    return 1;
}

/**
 * @brief        读一帧重力观测（每帧调用一次）
 * @param[out]   g 网格坐标系观测（非 NULL）
 * @return       0 成功；1 失败或参数非法（调用方沿用上一次的值）；
 *               2 无新样本（总线健康但 ODR 未到，调用方沿用上值且不得计失败）
 */
uint8_t pill_gravity_update(pill_gravity_t *g)
{
    sc7a20h_data_t data;
    uint8_t res;
    float gx;
    float gy;
    int32_t sx;
    int32_t sy;

    if (g == NULL)
    {
        return 1;
    }
    res = sc7a20h_basic_read(&data);
    if (res == 4u)
    {
        return 2; /* 无新样本（ODR 周期未到，总线健康）：沿用上值，非故障 */
    }
    if (res != 0u)
    {
        return 1;
    }

    /* 轴映射/符号 → 单位 g */
    gx = ((float)data.raw[PILL_GRAV_X_SRC] * (float)PILL_GRAV_X_SIGN) / PILL_GRAV_RAW_PER_G;
    gy = ((float)data.raw[PILL_GRAV_Y_SRC] * (float)PILL_GRAV_Y_SIGN) / PILL_GRAV_RAW_PER_G;

    /* ±0.03g 死区（与原版 liquidsim 的 zero_gate 等效，先于一切下游使用） */
    if ((gx > -PILL_GRAV_DEADZONE) && (gx < PILL_GRAV_DEADZONE))
    {
        gx = 0.0f;
    }
    if ((gy > -PILL_GRAV_DEADZONE) && (gy < PILL_GRAV_DEADZONE))
    {
        gy = 0.0f;
    }

    g->gx = gx;
    g->gy = gy;

    /* BMA530 2G 等效整数（ADR-A6）：s = g×16384，夹取防 int16 溢出（±2g 即 32768） */
    sx = (int32_t)(gx * PILL_GRAV_BMA_SCALE + ((gx >= 0.0f) ? 0.5f : -0.5f));
    sy = (int32_t)(gy * PILL_GRAV_BMA_SCALE + ((gy >= 0.0f) ? 0.5f : -0.5f));
    if (sx > INT16_MAX)
    {
        sx = INT16_MAX;
    }
    else if (sx < INT16_MIN)
    {
        sx = INT16_MIN;
    }
    if (sy > INT16_MAX)
    {
        sy = INT16_MAX;
    }
    else if (sy < INT16_MIN)
    {
        sy = INT16_MIN;
    }
    g->sx = (int16_t)sx;
    g->sy = (int16_t)sy;

#if PILL_DEBUG_LOG && PILL_GRAVITY_DEBUG
    /* P2 定向核对：每 500ms 打印一次；倾斜方向与打印符号对照，不符则改顶部四个宏 */
    {
        uint32_t now_ms = HAL_GetTick();
        if ((now_ms - s_dbg_last_ms) >= 500u)
        {
            s_dbg_last_ms = now_ms;
            PILL_LOG("[grav] gx=%d gy=%d sx=%d sy=%d\r\n",
                     (int)(gx * 1000.0f), (int)(gy * 1000.0f), (int)g->sx, (int)g->sy);
        }
    }
#endif

    return 0;
}
