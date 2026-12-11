/**
 * @file      life_sim.c
 * @brief     可移植生命游戏（Conway's Game of Life）核心源文件（18×6 胶囊场地）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/16  <td>1.0.0    <td>PixPill  <td>first upload（B3/S23 双缓冲 + 环面邻居 + 灭绝/停滞自动重播）
 * </table>
 */

/*
 * life_sim.c — L1 可移植核心（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 实现要点：
 *   - 场地：mask 有效格；create 时预计算 cell_map（格索引 → 压缩下标，无效格
 *     = LIFE_CELL_INVALID 墙）与 valid_list（压缩下标 → 格索引）；
 *   - 演化：cur/nxt 双缓冲各 cell_count 字节（只存有效格；墙不参与），
 *     邻居 = 18×6 全环面上的 8 邻域，落墙（无效格）记死；
 *   - 自动重播：evolve 内统计出生/死亡；种群 0 立即 reseed，
 *     出生+死亡==0 连续 stable_gens 代（静物）也 reseed；
 *   - 随机：16 位 LCG（1103515245/12345，与 snake_sim 同参数），
 *     首个 step 混入 now_ms 熵后重播一次（每次上电图案不同）；
 *   - 渲染：活=63 灭=0（每次 step 刷新，与代推进解耦）。
 * 允许 include：本模块头 + <stdlib.h>（malloc/free）+ <stddef.h>。
 */
#include "life_sim.h"
#include "pill_brightness.h"

#include <stddef.h>
#include <stdlib.h>

/* ---- 内置默认（life_config_t 传 0 时回落；固件侧数值在 pill_config.h） ---- */
#define LIFE_DEF_GEN_MS       500u
#define LIFE_DEF_STABLE_GENS  10u
#define LIFE_DEF_SEED_DENSITY 40u

#define LIFE_CELL_INVALID 0xFFFFu /**< cell_map 中无效格（墙）标记 */

/**
 * @defgroup life_sim_private_driver life sim private driver
 * @brief 文件内私有数据与辅助函数
 * @{
 */

/**
 * @brief  生命游戏对象实际结构体定义（对外不透明）
 */
struct life_sim {
    const uint8_t *mask;         /**< 指向外部掩码（存活期内须有效） */
    uint8_t        rows;         /**< 场地行数 */
    uint8_t        cols;         /**< 场地列数 */
    uint16_t       cell_count;   /**< 有效格数（cur/nxt/cells 缓冲长度） */
    uint8_t       *cells;        /**< 压缩渲染缓冲（行主序过掩码） */
    uint8_t       *cur;          /**< 当前代（压缩下标，0/1） */
    uint8_t       *nxt;          /**< 下一代（压缩下标，0/1） */
    uint16_t      *cell_map;     /**< 格索引 → cells 下标（墙 = LIFE_CELL_INVALID） */
    uint16_t      *valid_list;   /**< 压缩下标 → 格索引（演化/播种遍历用） */

    /* 配置副本（create 时定型） */
    uint16_t gen_ms;
    uint8_t  stable_gens;
    uint8_t  seed_density;

    /* 运行态 */
    uint32_t last_gen;     /**< 上一代时刻 */
    uint32_t last_now;     /**< 最近一次 step 的 now（restart 时间基线） */
    uint32_t generation;   /**< 累计代数（自动重播不归零） */
    uint16_t population;   /**< 活细胞数 */
    uint16_t stale;        /**< 连续零出生零死亡代数 */
    uint16_t reseed_count; /**< 自动重播累计次数 */
    uint32_t rand;         /**< LCG 状态 */
    uint8_t  seeded;       /**< 熵已混入标志 */
};

/**
 * @brief        LCG 伪随机（16 位输出）
 * @param[in]    *s 指向对象
 * @return       0..32767
 */
static uint16_t life_rand(struct life_sim *s)
{
    s->rand = s->rand * 1103515245u + 12345u;
    return (uint16_t)((s->rand >> 16) & 0x7FFFu);
}

/**
 * @brief        统计一格的存活邻居数（18×6 环面；落墙记死）
 * @param[in]    *s 指向对象
 * @param[in]    r 行坐标
 * @param[in]    c 列坐标
 * @return       0..8
 */
static uint8_t count_neighbors(const struct life_sim *s, uint8_t r, uint8_t c)
{
    static const int8_t dr[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
    static const int8_t dc[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
    uint8_t n = 0u;
    uint8_t i;

    for (i = 0u; i < 8u; i++)
    {
        /* r+R 保证非负后再回绕（int 运算，无符号提升陷阱） */
        uint8_t nr = (uint8_t)(((int)r + (int)s->rows + (int)dr[i]) % (int)s->rows);
        uint8_t nc = (uint8_t)(((int)c + (int)s->cols + (int)dc[i]) % (int)s->cols);
        uint16_t idx = s->cell_map[(uint16_t)nr * s->cols + nc];

        if ((idx != LIFE_CELL_INVALID) && (s->cur[idx] != 0u))
        {
            n++;
        }
    }
    return n;
}

/**
 * @brief        按当前 LCG 状态随机播种（并复位停滞计数、重算种群）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void reseed(struct life_sim *s)
{
    uint16_t n;
    uint16_t pop = 0u;

    for (n = 0u; n < s->cell_count; n++)
    {
        s->cur[n] = ((life_rand(s) % 100u) < s->seed_density) ? 1u : 0u;
        pop = (uint16_t)(pop + s->cur[n]);
    }
    s->population   = pop;
    s->stale        = 0u;
    s->reseed_count = (uint16_t)(s->reseed_count + 1u);
}

/**
 * @brief        推进一代（B3/S23 双缓冲）并做灭绝/停滞自动重播
 * @param[in]    *s 指向对象
 * @return       无
 */
static void evolve(struct life_sim *s)
{
    uint16_t n;
    uint16_t births = 0u;
    uint16_t deaths = 0u;
    uint16_t pop    = 0u;

    for (n = 0u; n < s->cell_count; n++)
    {
        uint16_t cell = s->valid_list[n];
        uint8_t  r    = (uint8_t)(cell / s->cols);
        uint8_t  c    = (uint8_t)(cell % s->cols);
        uint8_t  alive = s->cur[n];
        uint8_t  nb    = count_neighbors(s, r, c);
        uint8_t  nxt;

        if (alive != 0u)
        {
            nxt = ((nb == 2u) || (nb == 3u)) ? 1u : 0u; /* 存活：2/3 邻居 */
        }
        else
        {
            nxt = (nb == 3u) ? 1u : 0u;                 /* 繁殖：恰 3 邻居 */
        }
        s->nxt[n] = nxt;
        pop = (uint16_t)(pop + nxt);
        if ((nxt != 0u) && (alive == 0u))
        {
            births++;
        }
        if ((nxt == 0u) && (alive != 0u))
        {
            deaths++;
        }
    }

    /* 交换双缓冲 */
    {
        uint8_t *tmp = s->cur;
        s->cur = s->nxt;
        s->nxt = tmp;
    }
    s->population = pop;
    s->generation = s->generation + 1u;

    /* 自动重播：灭绝立即换种子；连续 K 代零出生零死亡（卡静物）也换 */
    if (pop == 0u)
    {
        reseed(s);
    }
    else if ((births + deaths) == 0u)
    {
        s->stale = (uint16_t)(s->stale + 1u);
        if (s->stale >= s->stable_gens)
        {
            reseed(s);
        }
    }
    else
    {
        s->stale = 0u;
    }
}

/**
 * @brief        刷新渲染缓冲（活=63 灭=0）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void render(struct life_sim *s)
{
    uint16_t n;

    for (n = 0u; n < s->cell_count; n++)
    {
        s->cells[n] = (s->cur[n] != 0u) ? PILL_BRIGHTNESS_MAX : 0u;
    }
}

/**
 * @}
 */

life_sim_t *life_sim_create(const life_config_t *cfg, uint32_t seed)
{
    struct life_sim *s;
    uint16_t i;
    uint16_t r;
    uint8_t  c;

    if ((cfg == NULL) || (cfg->mask == NULL) || (cfg->rows < 3u) || (cfg->cols < 3u))
    {
        return NULL;
    }

    s = (struct life_sim *)calloc(1u, sizeof(struct life_sim));
    if (s == NULL)
    {
        return NULL;
    }
    s->mask       = cfg->mask;
    s->rows       = cfg->rows;
    s->cols       = cfg->cols;
    s->cell_count = 0u;
    for (i = 0u; i < (uint16_t)(cfg->rows * cfg->cols); i++)
    {
        if (cfg->mask[i] != 0u)
        {
            s->cell_count++;
        }
    }
    if (s->cell_count < 4u)
    {
        life_sim_destroy(s);
        return NULL;
    }

    /* 配置副本（0 回落默认；密度夹取 [1,100]） */
    s->gen_ms      = (cfg->gen_ms != 0u) ? cfg->gen_ms : (uint16_t)LIFE_DEF_GEN_MS;
    s->stable_gens = (cfg->stable_gens != 0u) ? cfg->stable_gens : (uint8_t)LIFE_DEF_STABLE_GENS;
    s->seed_density = (cfg->seed_density != 0u) ? cfg->seed_density : (uint8_t)LIFE_DEF_SEED_DENSITY;
    if (s->seed_density > 100u)
    {
        s->seed_density = 100u;
    }
    s->rand = seed;

    /* 资源分配（半成品失败即整体回收） */
    s->cells      = (uint8_t *)malloc(s->cell_count);
    s->cur        = (uint8_t *)malloc(s->cell_count);
    s->nxt        = (uint8_t *)malloc(s->cell_count);
    s->cell_map   = (uint16_t *)malloc((size_t)cfg->rows * cfg->cols * sizeof(uint16_t));
    s->valid_list = (uint16_t *)malloc(s->cell_count * sizeof(uint16_t));
    if ((s->cells == NULL) || (s->cur == NULL) || (s->nxt == NULL) ||
        (s->cell_map == NULL) || (s->valid_list == NULL))
    {
        life_sim_destroy(s);
        return NULL;
    }

    /* 有效格表 / 压缩映射（行主序过掩码 = ADR-A2 显示总线同序） */
    {
        uint16_t n = 0u;

        for (r = 0u; r < cfg->rows; r++)
        {
            for (c = 0u; c < cfg->cols; c++)
            {
                uint16_t cell = (uint16_t)r * cfg->cols + c;

                if (cfg->mask[cell] == 0u)
                {
                    s->cell_map[cell] = LIFE_CELL_INVALID; /* 墙 */
                    continue;
                }
                s->cell_map[cell] = n;
                s->valid_list[n]  = cell;
                n++;
            }
        }
    }

    reseed(s);          /* 首次播种（确定性，来自 create 种子） */
    s->reseed_count = 0u; /* 计数只统计"自动重播"，首播不计 */
    return s;
}

void life_sim_destroy(life_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    free(sim->cells);
    free(sim->cur);
    free(sim->nxt);
    free(sim->cell_map);
    free(sim->valid_list);
    free(sim);
}

void life_sim_restart(life_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    reseed(sim);
    sim->reseed_count = (uint16_t)(sim->reseed_count - 1u); /* 手动重播不计入自动重播 */
    sim->last_gen = sim->last_now;
}

void life_sim_step(life_sim_t *sim, uint32_t now_ms)
{
    if (sim == NULL)
    {
        return;
    }
    sim->last_now = now_ms;
    if (sim->seeded == 0u)
    {
        sim->rand   = sim->rand ^ (now_ms * 2654435761u); /* 首帧混入熵 */
        sim->seeded = 1u;
        life_sim_restart(sim);                            /* 混熵后重播：每次上电图案不同 */
    }

    if ((uint32_t)(now_ms - sim->last_gen) >= sim->gen_ms)
    {
        sim->last_gen = now_ms;
        evolve(sim);
    }
    render(sim);
}

const uint8_t *life_sim_cells(const life_sim_t *sim)
{
    if (sim == NULL)
    {
        return NULL;
    }
    return sim->cells;
}

void life_sim_info(const life_sim_t *sim, life_info_t *out)
{
    if ((sim == NULL) || (out == NULL))
    {
        return;
    }
    out->generation   = sim->generation;
    out->population   = sim->population;
    out->reseed_count = sim->reseed_count;
}

void life_sim_set(life_sim_t *sim, uint8_t r, uint8_t c, uint8_t alive)
{
    uint16_t idx;

    if ((sim == NULL) || (r >= sim->rows) || (c >= sim->cols))
    {
        return;
    }
    idx = sim->cell_map[(uint16_t)r * sim->cols + c];
    if (idx == LIFE_CELL_INVALID)
    {
        return;
    }
    sim->cur[idx] = (alive != 0u) ? 1u : 0u;

    /* 直改盘面：重算种群并复位停滞计数（防测试播种被误判静物） */
    {
        uint16_t n;
        uint16_t pop = 0u;

        for (n = 0u; n < sim->cell_count; n++)
        {
            pop = (uint16_t)(pop + sim->cur[n]);
        }
        sim->population = pop;
        sim->stale      = 0u;
    }
}

uint8_t life_sim_get(const life_sim_t *sim, uint8_t r, uint8_t c)
{
    uint16_t idx;

    if ((sim == NULL) || (r >= sim->rows) || (c >= sim->cols))
    {
        return 0u;
    }
    idx = sim->cell_map[(uint16_t)r * sim->cols + c];
    if (idx == LIFE_CELL_INVALID)
    {
        return 0u;
    }
    return sim->cur[idx];
}
