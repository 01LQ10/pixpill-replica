/**
 * @file      dice_tetris_host_test.c
 * @brief     骰子点阵与俄罗斯方块调整的宿主回归测试
 *
 * 编译（仓库根目录）：
 *     cc -std=c99 -Wall -Wextra test/dice_tetris_host_test.c sim/dice_sim.c \
 *        sim/tetris_sim.c sim/pill_digits.c -I sim -o test/dice_tetris_host_test
 */
#include <stdint.h>
#include <stdio.h>

#include "dice_sim.h"
#include "tetris_sim.h"
#include "pill_brightness.h"

static int s_fail;

#define CHECK(cond, msg)                                      \
    do                                                        \
    {                                                         \
        if (!(cond))                                          \
        {                                                     \
            printf("[FAIL] %s (line %d)\n", (msg), __LINE__); \
            s_fail++;                                         \
        }                                                     \
    } while (0)

static const uint8_t s_dice_rows[6u][8u] = {
    {0x00u, 0x00u, 0x00u, 0x0Cu, 0x0Cu, 0x00u, 0x00u, 0x00u},
    {0x00u, 0x00u, 0x03u, 0x03u, 0x30u, 0x30u, 0x00u, 0x00u},
    {0x03u, 0x03u, 0x00u, 0x0Cu, 0x0Cu, 0x00u, 0x30u, 0x30u},
    {0x00u, 0x33u, 0x33u, 0x00u, 0x00u, 0x33u, 0x33u, 0x00u},
    {0x00u, 0x33u, 0x33u, 0x0Cu, 0x0Cu, 0x33u, 0x33u, 0x00u},
    {0x33u, 0x33u, 0x00u, 0x33u, 0x33u, 0x00u, 0x33u, 0x33u}
};

static tetris_config_t test_tetris_config(void)
{
    tetris_config_t cfg = {0};

    cfg.soft_ms = 300u;
    cfg.soft_min_ms = 60u;
    cfg.move_ms = 300u;
    cfg.rotate_ms = 500u;
    cfg.tilt_lsb = 4096;
    cfg.axis_ratio = 3u;
    cfg.ready_ms = 600u;
    cfg.ready_blink_ms = 100u;
    cfg.flash_ms = 200u;
    cfg.score_ms = 2000u;
    cfg.blink_ms = 250u;
    return cfg;
}

static uint8_t has_bright_tetris_pixels(const tetris_sim_t *sim)
{
    const uint8_t *cells = tetris_sim_cells(sim);
    uint8_t i;

    for (i = 0u; i < 96u; i++)
    {
        if (cells[i] == PILL_BRIGHTNESS_MAX)
        {
            return 1u;
        }
    }
    return 0u;
}

static uint8_t has_level_tetris_pixels(const tetris_sim_t *sim, uint8_t level)
{
    const uint8_t *cells = tetris_sim_cells(sim);
    uint8_t i;

    for (i = 0u; i < 96u; i++)
    {
        if (cells[i] == level)
        {
            return 1u;
        }
    }
    return 0u;
}

static void check_dice_face(const dice_sim_t *sim, uint8_t *seen)
{
    dice_info_t info;
    const uint8_t *cells = dice_sim_cells(sim);
    uint8_t r;
    uint8_t c;

    dice_sim_info(sim, &info);
    CHECK((info.face >= 1u) && (info.face <= 6u), "骰面值范围");
    if ((info.face >= 1u) && (info.face <= 6u))
    {
        uint8_t face = (uint8_t)(info.face - 1u);
        uint8_t mismatch = 0u;

        *seen |= (uint8_t)(1u << face);
        for (r = 0u; r < 8u; r++)
        {
            for (c = 0u; c < 6u; c++)
            {
                uint8_t actual = cells[(uint16_t)(r + 5u) * 6u + c];
                uint8_t expected = (uint8_t)((s_dice_rows[face][r] &
                                              (uint8_t)(1u << (5u - c))) != 0u);

                if ((actual != 0u) != (expected != 0u))
                {
                    if (mismatch == 0u)
                    {
                        printf("dice face %u mismatch at row %u col %u: got %u expected %u\n",
                               info.face, (unsigned)(r + 5u), c,
                               actual, expected);
                    }
                    mismatch = 1u;
                }
            }
        }
        CHECK(mismatch == 0u, "骰面点阵与字符预览一致");
    }
}

static void test_dice_layouts(void)
{
    uint8_t seen = 0u;
    uint32_t seed;

    for (seed = 1u; (seed <= 4096u) && (seen != 0x3Fu); seed++)
    {
        dice_sim_t *sim = dice_sim_create(NULL, seed);
        uint32_t now = (seed * 37u) ^ 0xACEDu;

        CHECK(sim != NULL, "骰子创建");
        if (sim == NULL)
        {
            return;
        }
        dice_sim_step(sim, now);
        check_dice_face(sim, &seen);
        dice_sim_restart(sim);
        dice_sim_step(sim, now + 1u);
        check_dice_face(sim, &seen);
        dice_sim_destroy(sim);
    }
    CHECK(seen == 0x3Fu, "测试遍历到全部六个骰面");
}

static void test_tetris_ready_and_drop_rate(void)
{
    tetris_config_t cfg = test_tetris_config();
    tetris_sim_t *sim = tetris_sim_create(&cfg, 0x1234u);
    tetris_info_t info;

    CHECK(sim != NULL, "俄罗斯方块创建");
    if (sim == NULL)
    {
        return;
    }
    tetris_sim_start(sim);
    CHECK(has_bright_tetris_pixels(sim) != 0u,
          "READY 首个闪烁相位点亮活动块");
    tetris_sim_step(sim, 0, 16384, 0u);
    tetris_sim_info(sim, &info);
    CHECK(info.state == TETRIS_STATE_READY, "READY 阶段不因强下倾提前结束");
    CHECK(info.py == 0, "READY 阶段忽略下倾");
    tetris_sim_step(sim, 0, 16384, 100u);
    CHECK(has_bright_tetris_pixels(sim) == 0u,
          "READY 第一灭相位");
    tetris_sim_step(sim, 0, 16384, 200u);
    CHECK(has_bright_tetris_pixels(sim) != 0u,
          "READY 第二亮相位");
    tetris_sim_step(sim, 0, 16384, 300u);
    CHECK(has_bright_tetris_pixels(sim) == 0u,
          "READY 第二灭相位");
    tetris_sim_step(sim, 0, 16384, 400u);
    CHECK(has_bright_tetris_pixels(sim) != 0u,
          "READY 第三亮相位");
    tetris_sim_step(sim, 0, 16384, 500u);
    CHECK(has_bright_tetris_pixels(sim) == 0u,
          "READY 第三灭相位");
    tetris_sim_step(sim, 0, 16384, 599u);
    tetris_sim_info(sim, &info);
    CHECK((info.state == TETRIS_STATE_READY) && (info.py == 0), "READY 持续至 600ms");
    tetris_sim_step(sim, 0, 16384, 600u);
    tetris_sim_info(sim, &info);
    CHECK((info.state == TETRIS_STATE_RUNNING) && (info.py == 0), "600ms 后结束准备且尚未下落");
    tetris_sim_step(sim, 0, 4096, 620u);
    tetris_sim_info(sim, &info);
    CHECK(info.py == 1, "进入软降后响应一次下倾");
    CHECK(has_level_tetris_pixels(sim, 48u) != 0u,
          "运行中活动块使用 48 级亮度");
    tetris_sim_step(sim, 0, 4096, 919u);
    tetris_sim_info(sim, &info);
    CHECK(info.py == 1, "基准下倾未满 300ms 不重复下落");
    tetris_sim_step(sim, 0, 4096, 920u);
    tetris_sim_info(sim, &info);
    CHECK(info.py == 2, "基准下倾每 300ms 下落一格");
    tetris_sim_step(sim, 0, 8192, 1070u);
    tetris_sim_info(sim, &info);
    CHECK(info.py == 3, "倾角加倍后软降间隔减半");
    tetris_sim_destroy(sim);
}

static void test_tetris_slow_fixed_controls(void)
{
    tetris_config_t cfg = test_tetris_config();
    tetris_sim_t *sim = NULL;
    tetris_info_t info;
    uint32_t seed;

    for (seed = 1u; seed < 64u; seed++)
    {
        sim = tetris_sim_create(&cfg, seed);
        if (sim != NULL)
        {
            tetris_sim_start(sim);
            tetris_sim_info(sim, &info);
            if (info.pkind != 1u)
            {
                break;
            }
            tetris_sim_destroy(sim);
            sim = NULL;
        }
    }
    CHECK(sim != NULL, "找到可观察旋转态的测试方块");
    if (sim == NULL)
    {
        return;
    }

    tetris_sim_step(sim, 0, 0, 0u);
    tetris_sim_step(sim, 0, 0, 600u);
    tetris_sim_step(sim, 0, -4096, 1000u);
    tetris_sim_info(sim, &info);
    CHECK(info.prot == 1u, "上倾首次旋转");
    tetris_sim_step(sim, 0, 0, 1001u);
    tetris_sim_step(sim, 0, -4096, 1002u);
    tetris_sim_info(sim, &info);
    CHECK(info.prot == 1u, "旋转冷却期间不重复");
    tetris_sim_step(sim, 0, 0, 1499u);
    tetris_sim_step(sim, 0, -4096, 1500u);
    tetris_sim_info(sim, &info);
    CHECK(info.prot == 2u, "旋转冷却 500ms 后再次响应");

    {
        int8_t x0 = info.px;

        tetris_sim_step(sim, 16384, 0, 1620u);
        tetris_sim_info(sim, &info);
        CHECK(info.px == (int8_t)(x0 + 1), "左右倾首次移动一格");
        tetris_sim_step(sim, 16384, 0, 1919u);
        tetris_sim_info(sim, &info);
        CHECK(info.px == (int8_t)(x0 + 1), "左右移动 300ms 内不重复");
        tetris_sim_step(sim, 16384, 0, 1920u);
        tetris_sim_info(sim, &info);
        CHECK(info.px == (int8_t)(x0 + 2), "左右移动固定 300ms 节拍");
    }
    tetris_sim_destroy(sim);
}

/* 消行后悬空块行为回归：1.4.0 恢复原版逻辑 —— 删行即上方整体下移一行，
 * 悬空格保持悬空不落底（列 5 行 5/6/10 预置悬空格 + 行 13 预满触发消行） */
static void test_tetris_line_clear_keeps_floating(void)
{
    tetris_config_t cfg = test_tetris_config();
    tetris_sim_t *sim = tetris_sim_create(&cfg, 0x1234u);
    tetris_info_t info;
    const uint8_t *cells;
    uint32_t now = 600u;
    uint8_t i;

    CHECK(sim != NULL, "消行场景创建");
    if (sim == NULL)
    {
        return;
    }
    tetris_sim_start(sim);
    tetris_sim_step(sim, 0, 0, 0u);
    tetris_sim_debug_fill(sim, 5u, 0x20u);
    tetris_sim_debug_fill(sim, 6u, 0x20u);
    tetris_sim_debug_fill(sim, 10u, 0x20u);
    tetris_sim_debug_fill(sim, 13u, 0x3Fu);

    tetris_sim_step(sim, 0, 16384, now);
    for (i = 0u; i < 40u; i++)
    {
        tetris_sim_info(sim, &info);
        if (info.state != TETRIS_STATE_RUNNING)
        {
            break;
        }
        now += 100u;
        tetris_sim_step(sim, 0, 16384, now);
    }
    tetris_sim_info(sim, &info);
    CHECK(info.state == TETRIS_STATE_FLASH, "方块锁定后进入消行闪烁");
    if (info.state == TETRIS_STATE_FLASH)
    {
        now += cfg.flash_ms;
        tetris_sim_step(sim, 0, 0, now);
        tetris_sim_info(sim, &info);
        CHECK(info.state == TETRIS_STATE_READY, "消行后新方块先进入准备阶段");
        CHECK(info.lines == 1u, "整行成功消除");

        /* 原版逻辑：悬空格只随整体下移一行、保持悬空（行 5/6 → 行 6/7，
         * 仍处场上部；落块无论锁在何处都不会覆盖这两格） */
        cells = tetris_sim_cells(sim);
        CHECK(cells[(uint16_t)(TETRIS_FIELD_TOP + 6u) * TETRIS_FIELD_W + 5u] ==
                  PILL_BRIGHTNESS_MAX,
              "悬空格（原行5）随整体下移一行且保持悬空");
        CHECK(cells[(uint16_t)(TETRIS_FIELD_TOP + 7u) * TETRIS_FIELD_W + 5u] ==
                  PILL_BRIGHTNESS_MAX,
              "悬空格（原行6）随整体下移一行且保持悬空");
    }
    tetris_sim_destroy(sim);
}

int main(void)
{
    test_dice_layouts();
    test_tetris_ready_and_drop_rate();
    test_tetris_slow_fixed_controls();
    test_tetris_line_clear_keeps_floating();

    if (s_fail == 0)
    {
        printf("dice/tetris host self-test OK\n");
        return 0;
    }
    printf("dice/tetris host self-test FAILED (%d)\n", s_fail);
    return 1;
}
