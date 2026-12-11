/**
 * @file      pill_shake_host_test.c
 * @brief     摇动手势双阈值分级的宿主时序注入自检（轻摇=应用内操作，重摇=模式切换）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（兑现 pill_shake.c 注释承诺的单元测试；双阈值时序注入）
 * </table>
 */

/*
 * pill_shake_host_test.c — 摇动手势检测器（App/core/pill_shake.c）的宿主自检
 *
 * 编译（仓库根目录）：
 *     cc -std=c99 -Wall -Wextra test/pill_shake_host_test.c App/core/pill_shake.c \
 *        -I App/core -I App/sys -o test/pill_shake_host_test && ./test/pill_shake_host_test
 *
 * 覆盖场景（时序注入，20ms 帧距模拟固件 50Hz 采样）：
 *   T1 3 次翻转：两级都无触发；
 *   T2 第 4 次翻转（= 切换的一半）：仅轻摇触发；
 *   T3 续到第 8 次翻转：重摇触发，且不再重复轻摇；
 *   T4 窗口超时清零：3 次翻转重新计数不误触，第 4 次再触发轻摇；
 *   T5 慢翻转（400ms/次，模拟蛇操纵节奏 800ms 才能换向）：永不累计达标；
 *   T6 首帧方向偏置（原版语义保留）：首个负向信号被忽略。
 */
#include <stdio.h>
#include <stdint.h>

#include "pill_shake.h"
#include "pill_config.h"

static int s_fail;  /**< 断言失败累计 */
static int s_major; /**< 重摇（模式切换）累计触发 */
static int s_app;   /**< 轻摇（应用内操作）累计触发 */
static int s_parity; /**< 翻转极性游标：跨 burst 连续交替（每次 burst 从 i=0 重置会同向漏翻） */

/**
 * @brief        断言并打印结果（与 example_host.c 同风格）
 * @param[in]    cond 非 0 = 通过
 * @param[in]    *name 场景名
 * @return       无
 */
static void check(int cond, const char *name)
{
    printf("[%s] %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond)
    {
        s_fail = 1;
    }
}

/**
 * @brief        模拟 fsm 每帧喂入一帧并消费两级标志（20ms 帧距）
 * @param[in]    sx X 轴 LSB
 * @param[in]    *t 时间游标（内部前移 20ms）
 * @return       无
 */
static void feed(int16_t sx, uint32_t *t)
{
    pill_shake_update(sx, *t);
    *t += 20u;
    if (pill_shake_fired() != 0u)
    {
        s_major++;
    }
    if (pill_shake_fired_app() != 0u)
    {
        s_app++;
    }
}

/**
 * @brief        连续 n 次翻转（正负交替，每帧距 20ms，全部落在 620ms 窗口内）
 * @param[in]    n 翻转次数
 * @param[in]    *t 时间游标
 * @return       无
 */
static void burst(int n, uint32_t *t)
{
    int i;

    for (i = 0; i < n; i++)
    {
        feed((s_parity++ % 2 == 0) ? 12000 : -12000, t);
    }
}

/**
 * @brief        窗口超时空档（>620ms 不喂有效信号）
 * @param[in]    *t 时间游标
 * @return       无
 */
static void gap(uint32_t *t)
{
    *t += 700u;
}

int main(void)
{
    uint32_t t = 0u;
    int i;

    /* T1~T3 同一抖动串：3 翻转无触发 → 第 4 次轻摇 → 第 8 次重摇 */
    pill_shake_reset();
    s_major = 0;
    s_app   = 0;
    burst((int)PILL_SHAKE_FLIPS_APP - 1, &t);
    check((s_app == 0) && (s_major == 0), "T1 半程-1 翻转：两级无触发");
    burst(1, &t);
    check((s_app == 1) && (s_major == 0), "T2 半程第 4 翻：仅轻摇");
    burst((int)PILL_SHAKE_FLIPS - (int)PILL_SHAKE_FLIPS_APP, &t);
    check((s_app == 1) && (s_major == 1), "T3 全程序第 8 翻：重摇且不重复轻摇");

    /* T4 超时清零：3 翻不误触，第 4 翻再触发轻摇 */
    gap(&t);
    burst((int)PILL_SHAKE_FLIPS_APP - 1, &t);
    check((s_app == 1) && (s_major == 1), "T4 超时后 3 翻重新计数不误触");
    burst(1, &t);
    check((s_app == 2) && (s_major == 1), "T4 再到半程：轻摇第二次");

    /* T5 慢翻转（400ms/次，6 次）：蛇操纵 800ms 才能换向，更慢，永不达标 */
    gap(&t);
    for (i = 0; i < 6; i++)
    {
        feed((i % 2 == 0) ? 12000 : -12000, &t);
        t += 380u; /* feed 内已 +20ms，合计 400ms/翻 */
    }
    check((s_app == 2) && (s_major == 1), "T5 慢翻转永不累计达标（操纵正交）");

    /* T6 首帧方向偏置：首个负向信号被忽略（原版语义保留） */
    pill_shake_reset();
    s_parity = 0; /* 显式重置极性：reset 后首翻须为正向才计数 */
    s_major = 0;
    s_app   = 0;
    t += 700u;
    feed(-12000, &t); /* 初值即“负”：同方向忽略，不计数 */
    burst(4, &t);     /* 其后 4 次计数翻转（首翻为正）才到半程 */
    check((s_app == 1) && (s_major == 0), "T6 首个负向被忽略（原版偏置）");

    if (!s_fail)
    {
        printf("shake self-test OK\n");
    }
    return s_fail;
}
