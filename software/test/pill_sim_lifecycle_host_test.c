/**
 * @file      pill_sim_lifecycle_host_test.c
 * @brief     pill_sim 单模式驻留生命周期的宿主自检（进模式创建 / 切走销毁）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（内存整改回归：六模式 create/destroy 循环 + 幂等 init + 切换 churn）
 * <tr><td>2026/10/18  <td>1.1.0    <td>PixPill  <td>P13 扩展：七模式轮转（插入蜡烛，沙→液→蜡烛→蛇→骰子→方块→生命→沙）
 * <tr><td>2026/10/19  <td>1.2.0    <td>PixPill  <td>循环顺序调整（用户定稿）：方块↔骰子互换 → 沙→液→蜡烛→蛇→方块→骰子→生命→沙
 * </table>
 */

/*
 * pill_sim_lifecycle_host_test.c — pill_sim.c（App/core，L3 纯逻辑）的宿主自检
 *
 * 背景（2026-10-17 内存整改，用户定稿）：六引擎常驻会把堆（固件上限 5520B）
 * 打爆导致 [app] init FAIL；改为单模式驻留 —— init 只建默认模式，toggle =
 * 销毁旧模式资源（沙含拓扑）→ 创建新模式。本测试在宿主上跑完整生命周期，
 * 保证 create/destroy 成对（泄漏/双释放会表现为宿主堆崩溃或后续模式 step 失败）。
 *
 * 编译（仓库根目录）：
 *     cc -std=c99 -Wall -Wextra test/pill_sim_lifecycle_host_test.c App/core/pill_sim.c \
 *        sim/liquid_sim.c sim/sand_sim.c sim/snake_sim.c sim/dice_sim.c sim/tetris_sim.c \
 *        sim/life_sim.c sim/candle_sim.c sim/pill_geometry.c sim/pill_digits.c sim/inv_sqrt.c \
 *        -I App/core -I App/sys -I App/port -I sim -o test/pill_sim_lifecycle_host_test
 *
 * 覆盖场景：
 *   T1 init 成功：默认模式引擎已建、cells 非 NULL；
 *   T2 一次完整七模式循环：切换序 = 沙→液→蜡烛→蛇→方块→骰子→生命→沙，
 *      每模式 step 返回 0、cells 非 NULL、节拍合理、轻摇分发不崩；
 *   T3 切换 churn 500 次 + 连续 step：create/destroy 成对，无泄漏累积/双释放；
 *   T4 幂等 init：第二次 pill_sim_init() 走全量清理路径仍返回 0。
 */
#include <stdio.h>
#include <stdint.h>

#include "pill_sim.h"
#include "pill_geometry.h"

static int s_fail; /**< 断言失败累计 */

/**
 * @brief      断言宏（失败打印并累计，不中断后续用例）
 */
#define CHECK(cond, msg)                                        \
    do                                                          \
    {                                                           \
        if (!(cond))                                            \
        {                                                       \
            printf("[FAIL] %s (line %d)\n", (msg), __LINE__);   \
            s_fail++;                                           \
        }                                                       \
    } while (0)

/**
 * @brief      模式名（断言失败时可读输出）
 */
static const char *mode_name(pill_mode_t m)
{
    switch (m)
    {
        case PILL_MODE_LIQUID: return "LIQUID";
        case PILL_MODE_SAND:   return "SAND";
        case PILL_MODE_SNAKE:  return "SNAKE";
        case PILL_MODE_DICE:   return "DICE";
        case PILL_MODE_TETRIS: return "TETRIS";
        case PILL_MODE_LIFE:   return "LIFE";
        case PILL_MODE_CANDLE: return "CANDLE";
        default:               return "?";
    }
}

/**
 * @brief      期望的下一个模式（沙→液→蜡烛→蛇→方块→骰子→生命→沙，与固件循环一致；
 *             2026-10-19 方块↔骰子互换定稿）
 */
static pill_mode_t expect_next(pill_mode_t cur)
{
    switch (cur)
    {
        case PILL_MODE_SAND:   return PILL_MODE_LIQUID;
        case PILL_MODE_LIQUID: return PILL_MODE_CANDLE;
        case PILL_MODE_CANDLE: return PILL_MODE_SNAKE;
        case PILL_MODE_SNAKE:  return PILL_MODE_TETRIS;
        case PILL_MODE_TETRIS: return PILL_MODE_DICE;
        case PILL_MODE_DICE:   return PILL_MODE_LIFE;
        default:               return PILL_MODE_SAND;
    }
}

/**
 * @brief      单帧推进 + 每模式必过项检查
 */
static void step_and_check(const char *tag, pill_mode_t expect_mode, uint32_t *t)
{
    pill_gravity_t g;
    uint32_t period;

    g.gx = 1.0f;   /* 平躺 +1g（液体有流量、沙满速倾泻） */
    g.gy = 0.0f;
    g.sx = 16384;  /* 1g 等效 LSB：重摇量级，操纵/倾倒全激活 */
    g.sy = 0;

    CHECK(pill_sim_mode() == expect_mode, tag);
    CHECK(pill_sim_cells() != NULL, "cells 非 NULL");
    CHECK(pill_sim_step(&g, *t) == 0u, "step 返回 0");
    {
        const uint8_t *cells = pill_sim_cells();
        uint16_t i;

        if (cells == NULL)
        {
            CHECK(0, "step 后 cells 仍可读取");
        }
        else
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                CHECK(cells[i] <= PILL_BRIGHTNESS_MAX, "cells 亮度在 0..63 范围内");
            }
        }
    }

    period = pill_sim_next_period_ms();
    CHECK(period <= 1000u, "节拍 <= 1000ms");

    pill_sim_app_action(); /* 各模式轻摇分发：引擎常驻于本模式，不许崩 */
    *t += (period + 20u);  /* 推进时间并留 20ms 余量，喂给下一次 step */
}

int main(void)
{
    uint32_t t = 0u;
    int i;

    /* T1 init */
    CHECK(pill_sim_init() == 0u, "T1 init 返回 0");
    CHECK(pill_sim_cells() != NULL, "T1 init 后 cells 非 NULL");
    printf("[T1] init ok, default mode = %s\n", mode_name(pill_sim_mode()));

    /* T2 一次完整七模式循环（切 7 次回到默认），每模式 step + 轻摇 */
    {
        pill_mode_t start = pill_sim_mode();

        for (i = 0; i < 7; i++)
        {
            pill_mode_t cur = pill_sim_mode();

            step_and_check("T2 切换前模式", cur, &t);
            pill_sim_toggle_mode();
            CHECK(pill_sim_mode() == expect_next(cur), "T2 切换序");
        }
        CHECK(pill_sim_mode() == start, "T2 七次切换回到起点");
        printf("[T2] seven-mode cycle ok: %s -> ... -> %s\n",
               mode_name(start), mode_name(pill_sim_mode()));
    }

    /* T3 churn：500 次切换 + 每次 step（create/destroy 成对；宿主堆崩溃即失败） */
    for (i = 0; i < 500; i++)
    {
        pill_gravity_t g;
        pill_mode_t before = pill_sim_mode();

        pill_sim_toggle_mode();
        CHECK(pill_sim_mode() == expect_next(before), "T3 切换序");
        g.gx = 0.0f; g.gy = 1.0f; g.sx = 0; g.sy = 16384;
        CHECK(pill_sim_step(&g, t) == 0u, "T3 churn step");
        CHECK(pill_sim_cells() != NULL, "T3 churn cells");
        t += 40u;
    }
    printf("[T3] 500 toggle/step cycles ok (no leak/abort)\n");

    /* T4 幂等 init：全量清理七模式资源后重建默认模式 */
    CHECK(pill_sim_init() == 0u, "T4 二次 init 返回 0");
    step_and_check("T4 init 后模式", pill_sim_mode(), &t);
    printf("[T4] idempotent init ok\n");

    if (s_fail == 0)
    {
        printf("pill_sim lifecycle self-test OK\n");
        return 0;
    }
    printf("pill_sim lifecycle self-test FAILED (%d)\n", s_fail);
    return 1;
}
