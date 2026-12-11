/**
 * @file      pill_shake.c
 * @brief     摇晃手势检测源文件（双阈值分级：轻摇=应用内操作，重摇=模式切换）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P4 落地：原版 gestureDetect 逐行移植（翻转计数 + 620ms 窗口）
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>手势分工整改：半程轻摇触发应用内操作（计数不清零），全程序重摇照旧切模式
 * </table>
 */

/*
 * pill_shake.c — L3 纯逻辑（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 移植原版 cpp_main.cpp 的 gestureDetect（语义一致，含首帧方向偏置：
 * 上一方向初值为“负”，首个计数必须来自正向过阈值）+ 双阈值分级：
 *   - sx > PILL_SHAKE_THR_LSB(10000) 记正向，sx < -THR 记负向，区间内忽略；
 *   - 与上一方向相同 → 不计数；方向翻转 → 计数 +1（首翻转同时打窗口起点）；
 *   - 若已在窗口外，先清零再计（原版 count>0 && 超时 分支）；
 *   - 计数到 PILL_SHAKE_FLIPS_APP（= 切换的一半，4）→ 置轻摇标志（计数不清零）；
 *   - 计数达 PILL_SHAKE_FLIPS(8) → 置重摇标志并整体清零（轻摇未消费则一并作废）。
 * 状态保存在本文件 static 变量中，头文件只暴露四个入口（规则 R5）。
 * 单元测试脚本：test/pill_shake_host_test.c（时序注入，宿主可测）。
 */
#include "pill_shake.h"
#include "pill_config.h"

static uint8_t  s_count;      /**< 窗口内翻转计数 */
static uint8_t  s_positive;   /**< 上一方向：1 正 / 0 负（初值 0 = 原版 shake_positive=false） */
static uint32_t s_first_ms;   /**< 当前窗口首翻转时刻 */
static uint8_t  s_fired;      /**< 重摇触发标志（读取即消费） */
static uint8_t  s_app_fired;  /**< 轻摇触发标志（读取即消费；重摇/超时一并清零） */

/**
 * @brief      复位手势状态（清计数与窗口起点）
 * @param      无
 * @return     无
 */
void pill_shake_reset(void)
{
    s_count      = 0u;
    s_positive   = 0u; /* 原版 shake_positive = false：首个负向信号因方向相等被忽略，首个正向信号直接计数 */
    s_first_ms   = 0u;
    s_fired      = 0u;
    s_app_fired  = 0u;
}

/**
 * @brief        逐帧喂入 X 轴等效原始值，推进手势状态机
 * @param[in]    sx X 轴等效 LSB（pill_gravity_t.sx）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无
 * @note 轻摇/重摇分别经 pill_shake_fired_app()/pill_shake_fired() 消费；
 * 重摇触发即清计数与两级标志，可连续触发。
 */
void pill_shake_update(int16_t sx, uint32_t now_ms)
{
    uint8_t is_pos;
    uint8_t new_dir;

    /* 有效方向信号：|sx| > 阈值；区间内保持原状态（原版直接 return false） */
    if (sx > (int16_t)PILL_SHAKE_THR_LSB)
    {
        is_pos = 1u;
    }
    else if (sx < -(int16_t)PILL_SHAKE_THR_LSB)
    {
        is_pos = 0u;
    }
    else
    {
        return;
    }

    /* 与上一方向比较（初值“负”即原版行为：首个负向信号被忽略、首个正向信号即计数） */
    new_dir = is_pos;
    if (new_dir == s_positive)
    {
        return; /* 同方向：未翻转 */
    }

    if (s_count == 0u)
    {
        s_first_ms = now_ms; /* 首翻转：打窗口起点 */
    }
    else if ((uint32_t)(now_ms - s_first_ms) > PILL_SHAKE_WINDOW_MS)
    {
        s_count     = 0u;     /* 窗口超时：清零（轻摇标志若未消费一并作废） */
        s_app_fired = 0u;
        s_first_ms  = now_ms;
    }

    s_positive = new_dir;
    s_count++;

    if (s_count == PILL_SHAKE_FLIPS_APP)
    {
        s_app_fired = 1u; /* 轻摇半程：应用内操作（计数不清零，继续数向切换阈值） */
    }

    if (s_count >= PILL_SHAKE_FLIPS)
    {
        s_count     = 0u;
        s_app_fired = 0u; /* 重摇达标：整体清零（轻摇若未消费则随本次一并作废） */
        s_fired     = 1u;
    }
}

/**
 * @brief        查询是否触发重摇（读取即消费）
 * @param        无
 * @return       1 触发过（读后清零）；0 未触发
 */
uint8_t pill_shake_fired(void)
{
    uint8_t ret = s_fired;

    s_fired = 0u;
    return ret;
}

/**
 * @brief        查询是否触发轻摇（读取即消费）
 * @param        无
 * @return       1 触发过（读后清零）；0 未触发
 */
uint8_t pill_shake_fired_app(void)
{
    uint8_t ret = s_app_fired;

    s_app_fired = 0u;
    return ret;
}
