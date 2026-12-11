/**
 * @file      dice_sim.c
 * @brief     可移植骰子游戏核心源文件（2×2 点阵骰面，轻摇掷骰）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P11：LCG 熵 + 翻面序列 + 5×5 骰面渲染）
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>骰面整改：无外框纯点阵，点 = 2×2 像素带间隔居中；
 *                                                   渲染改走 cell_map 压缩（修 18×6 直写屏上错位）
 * <tr><td>2026/10/18  <td>1.2.0     <td>PixPill  <td>采用确认的 1–6 点阵图案，4/5 点位对称
 * </table>
 */

/*
 * dice_sim.c — L1 可移植核心（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 实现要点：
 *   - 骰面：无外框，按确认的 8×6 像素图案渲染（每个点块 2×2 像素）；
 *     面阵行 5..12 居中于 18 行屏（上下各 5 行边距），列向左右对称居中；
 *   - 渲染：18×6 场景坐标经 cell_map（pill_cell_map()）压缩写入前 96 字节；
 *     cell_map 为 NULL 时退回行主序直写（仅宿主调试）；
 *   - 翻面：换面步长 = 1 + rand%5（保证与上一面不同，无循环同面）；
 *   - 定格：now - 起掷时刻 >= roll_ms → rolling=0，末面保持；
 *   - 熵：首个 step 以 seed^now_ms 混入，此后 16 位 LCG（与 snake 同参）。
 * 允许 include：本模块头 + <stdlib.h>（malloc/free）+ <stddef.h>。
 */


/*


1:
------
------
------
--##--
--##--
------
------
------

2:
------
------
----##
----##
##----
##----
------
------

3:
----##
----##
------
--##--
--##--
------
##----
##----

4:
------
##--##
##--##
------
------
##--##
##--##
------

5:
------
##--##
##--##
--##--
--##--
##--##
##--##
------

6:
##--##
##--##
------
##--##
##--##
------
##--##
##--##


*/


#include "dice_sim.h"
#include "pill_brightness.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ---- 内置默认（dice_config_t 传 0 时回落；固件侧数值在 pill_config.h） ---- */
#define DICE_DEF_ROLL_MS 600u
#define DICE_DEF_FACE_MS 80u

#define DICE_ROWS 18u            /**< 屏行数（几何固定） */
#define DICE_COLS 6u             /**< 屏列数（几何固定） */
#define DICE_CELL_INVALID 0xFFFFu /**< cell_map 中无效格（墙）标记 */

/** @brief 用户确认的骰面 8×6 像素图；每个 1 bit 对应一个亮灯像素 */
static const uint8_t s_face_rows[6u][8u] = {
    {0x00u, 0x00u, 0x00u, 0x0Cu, 0x0Cu, 0x00u, 0x00u, 0x00u},
    {0x00u, 0x00u, 0x03u, 0x03u, 0x30u, 0x30u, 0x00u, 0x00u},
    {0x03u, 0x03u, 0x00u, 0x0Cu, 0x0Cu, 0x00u, 0x30u, 0x30u},
    {0x00u, 0x33u, 0x33u, 0x00u, 0x00u, 0x33u, 0x33u, 0x00u},
    {0x00u, 0x33u, 0x33u, 0x0Cu, 0x0Cu, 0x33u, 0x33u, 0x00u},
    {0x33u, 0x33u, 0x00u, 0x33u, 0x33u, 0x00u, 0x33u, 0x33u}
};

struct dice_sim
{
    dice_config_t cfg;    /**< 参数表（已归一，无 0 字段） */
    uint8_t  cells[DICE_ROWS * DICE_COLS]; /**< 帧缓冲（108 字节场景空间；
                                             * 有效输出 = 经 cell_map 压缩的前 96 字节） */
    uint8_t  face;        /**< 当前面值 1..6 */
    uint8_t  rolling;     /**< 1 翻面中 */
    uint8_t  seeded;      /**< 熵已混入标志 */
    uint8_t  pending;     /**< restart 后首帧以新熵选面 */
    uint32_t rand;        /**< LCG 状态 */
    uint32_t seed;        /**< 创建种子 */
    uint32_t roll_end;    /**< 定格时刻 */
    uint32_t flip_ms;     /**< 上次换面时刻 */
    uint32_t last_now;    /**< 最近一次 step 的 now（起掷时间基线） */
};

/**
 * @brief        LCG 伪随机（16 位输出）
 * @param[in]    *s 指向对象
 * @return       0..32767
 */
static uint16_t dice_rand(struct dice_sim *s)
{
    s->rand = s->rand * 1103515245u + 12345u;
    return (uint16_t)((s->rand >> 16) & 0x7FFFu);
}

/**
 * @brief        换一面（步长 1..5，必不等于当前面）
 * @param[in]    *s 指向对象
 * @return       新面值
 */
static uint8_t next_face(struct dice_sim *s)
{
    uint8_t step = (uint8_t)(1u + (dice_rand(s) % 5u));
    uint8_t f    = (uint8_t)(s->face + step);

    if (f > 6u)
    {
        f = (uint8_t)(f - 6u);
    }
    s->face = f;
    return f;
}

/**
 * @brief        点亮一个骰面像素（经 cell_map 压缩写入）
 * @param[in]    *s 指向对象
 * @param[in]    r 屏幕场景行
 * @param[in]    c 屏幕列
 * @return       无
 */
static void set_pixel(struct dice_sim *s, uint8_t r, uint8_t c)
{
    uint16_t cell = (uint16_t)r * DICE_COLS + c;
    uint16_t idx  = (s->cfg.cell_map != NULL) ? s->cfg.cell_map[cell] : cell;

    if (idx != DICE_CELL_INVALID)
    {
        s->cells[idx] = PILL_BRIGHTNESS_MAX;
    }
}

/**
 * @brief        渲染骰面到帧缓冲（无外框，2×2 点阵按面值点亮，255/0）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void render(struct dice_sim *s)
{
    const uint8_t *rows = s_face_rows[(uint16_t)(s->face - 1u)];
    uint8_t i;
    uint8_t c;

    for (i = 0u; i < (uint8_t)(DICE_ROWS * DICE_COLS); i++)
    {
        s->cells[i] = 0u;
    }
    for (i = 0u; i < 8u; i++)
    {
        for (c = 0u; c < (uint8_t)DICE_COLS; c++)
        {
            if ((rows[i] & (uint8_t)(1u << (5u - c))) != 0u)
            {
                set_pixel(s, (uint8_t)(5u + i), c);
            }
        }
    }
}

dice_sim_t *dice_sim_create(const dice_config_t *cfg, uint32_t seed)
{
    struct dice_sim *s = (struct dice_sim *)malloc(sizeof(struct dice_sim));

    if (s == NULL)
    {
        return NULL;
    }
    (void)memset(s, 0, sizeof(struct dice_sim));
    s->cfg.roll_ms  = ((cfg != NULL) && (cfg->roll_ms != 0u)) ? cfg->roll_ms : DICE_DEF_ROLL_MS;
    s->cfg.face_ms  = ((cfg != NULL) && (cfg->face_ms != 0u)) ? cfg->face_ms : DICE_DEF_FACE_MS;
    s->cfg.cell_map = (cfg != NULL) ? cfg->cell_map : NULL; /* NULL = 行主序直写（宿主调试） */
    s->seed = seed;
    s->rand = seed;
    s->face = 1u; /* pending 选面前的占位面 */
    s->pending = 1u;
    render(s);
    return s;
}

void dice_sim_destroy(dice_sim_t *sim)
{
    if (sim != NULL)
    {
        free(sim);
    }
}

void dice_sim_restart(dice_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    sim->rolling = 0u;
    sim->pending = 1u; /* 首帧以新鲜熵重选一面（进模式语义） */
}

void dice_sim_roll(dice_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    sim->rolling  = 1u;
    sim->roll_end = sim->last_now + sim->cfg.roll_ms;
    sim->flip_ms  = sim->last_now;
}

void dice_sim_step(dice_sim_t *sim, uint32_t now_ms)
{
    if (sim == NULL)
    {
        return;
    }
    sim->last_now = now_ms;
    if (sim->seeded == 0u)
    {
        sim->rand   = sim->seed ^ now_ms; /* 首个 step 混入熵 */
        sim->seeded = 1u;
        (void)dice_rand(sim);
    }
    if (sim->pending != 0u)
    {
        sim->pending = 0u;
        (void)next_face(sim);
    }
    if (sim->rolling != 0u)
    {
        if ((uint32_t)(now_ms - sim->flip_ms) >= sim->cfg.face_ms)
        {
            sim->flip_ms = now_ms;
            (void)next_face(sim);
        }
        if ((int32_t)(now_ms - sim->roll_end) >= 0)
        {
            sim->rolling = 0u; /* 定格，末面保持 */
        }
    }
    render(sim);
}

const uint8_t *dice_sim_cells(const dice_sim_t *sim)
{
    if (sim == NULL)
    {
        return NULL;
    }
    return sim->cells;
}

void dice_sim_info(const dice_sim_t *sim, dice_info_t *out)
{
    if ((sim == NULL) || (out == NULL))
    {
        return;
    }
    out->face    = sim->face;
    out->rolling = sim->rolling;
}
