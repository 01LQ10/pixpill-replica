/**
 * @file      candle_sim.c
 * @brief     可移植模拟蜡烛（Fire2012 火焰热场）核心源文件（18×6 胶囊满屏火焰）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/18  <td>1.0.0    <td>PixPill  <td>first upload（Fire2012 三步管线 2D 重力化 + 阵风包络 + 吹熄/复燃）
 * <tr><td>2026/10/18  <td>1.1.0    <td>PixPill  <td>真机一轮反馈整改：删重力倾斜跟随（方向固定屏底根部、热源只在根行），
 *                                                   降温噪声改“3/4 定值 + 1/4 随机”折半方差、扩散抖动 25%→3%、烛光抖动 32→8、
 *                                                   阵风增益 255→96 —— 火焰稳定优先，仅随加速度阵风波动
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>三轮定稿：方向固定（削减随重力改变方向）保留为唯一削减项，
 *                                                   其余参数恢复 1.0.0 原始值（降温纯随机、扩散抖动基率 25%、
 *                                                   烛光抖动 32、阵风增益 255）
 * <tr><td>2026/10/18  <td>1.3.0    <td>PixPill  <td>竖直重力感应：只看 gy 符号（±orient_lsb 死区，配置新增字段），
 *                                                   死区外两态切换屏底/屏顶根部（漂移来向与点火根行随之翻转，
 *                                                   旧端热场自然冷却、新端火花起势），带内保持原向；gx 不参与换向
 * </table>
 */

/*
 * candle_sim.c — L1 可移植核心（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 算法骨架：Mark Kriegsman Fire2012（FastLED 示例，MIT），三步逐 tick 推进：
 *   ① Cooling：每格随机降温 rand(0,cooling+2) + 阵风附加；
 *   ② Drift & Diffuse：每格从“来向”（固定 = 屏底方向）1/2 步之遥的旧值拉取
 *      (d1 + 2×d2)/3（原版 (heat[k-1]+2×heat[k-2])/3 的固定竖直方向化），
 *      横向随机抖动（基率 1/4，阵风抬升）做扩散与火舌摆动；
 *   ③ Sparks：热源根行（row = rows-1，无效格向上回溯 ≤2 行）随机列点燃，
 *      以 sparking/256 概率补 160..255 热量。
 * 每 tick 收尾：EXTINGUISH 线性淡出（heat×level>>8，level 归零即全清转 OUT）、
 * 全局烛光抖动 flick = 255-rand(0,flicker+阵风/4)、阵风百分比衰减。
 *
 * 方向与重力（2026-10-18 二轮定稿，真机一轮反馈：火焰不稳、倾斜后从四周
 * 乱冒且根部消失；1.3.0 用户新增竖直感应）：
 *   - 竖直两态换向：只感应重力竖直分量 gy —— 死区（±orient_lsb）外两态
 *     切换（> +lsb 屏底根部向屏顶舔 / < −lsb 屏顶根部向屏底舔），带内
 *     保持原向（横持/斜持不抖动）；**不随倾斜连续跟随**（1.0.0 的
 *     grav_q4 热源边选择机制不恢复）；
 *   - 重力观测另一用途作加速度源：step 内以 |Δg|（扣 0.08g 死区）抬升
 *     阵风 gust，tick 内百分比衰减归零；阵风放大扩散抖动、降温与压暗
 *     → 摇动产生波动、静置回稳；
 *   - 三轮定稿（2026-10-18）：其余恢复 1.0.0 原始参数（降温纯随机、
 *     抖动基率 25%、烛光抖动 32、阵风增益 255）。
 *
 * 渲染（每次 step 刷新）：out = (h×h)>>8（gamma≈2 等效 fire palette 的
 * 暗压亮提）× flick>>8，按 valid_list 压成 cells[]（行主序过掩码 = ADR-A2）；
 * 同趟累计 heat_max / lit_count / 加权质心（cx_q8/cy_q8，自检断言用）。
 *
 * 随机：16 位 LCG（1103515245/12345，与 snake/life 同参数），首个 step 混入
 * now_ms 熵（每次上电火焰抖动不同）。
 * 允许 include：本模块头 + <stdlib.h>（malloc/free）+ <stddef.h> + <string.h>。
 */
#include "candle_sim.h"
#include "pill_brightness.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ---- 内置默认（candle_config_t 传 0 时回落；固件侧数值在 pill_config.h） ---- */
#define CANDLE_DEF_TICK_MS    40u
#define CANDLE_DEF_COOLING    34u
#define CANDLE_DEF_SPARKING   96u
#define CANDLE_DEF_GUST_GAIN  255u
#define CANDLE_DEF_GUST_DECAY 10u
#define CANDLE_DEF_FLICKER    32u
#define CANDLE_DEF_BLOW_MS    400u
#define CANDLE_DEF_RELIGHT_MS 300u
#define CANDLE_DEF_ORIENT_LSB 0.30f

#define CANDLE_GUST_THR 0.08f /**< 阵风起征死区（g，压掉静置噪声泵入） */

/**
 * @defgroup candle_sim_private_driver candle sim private driver
 * @brief 文件内私有数据与辅助函数
 * @{
 */

/**
 * @brief  模拟蜡烛对象实际结构体定义（对外不透明）
 */
struct candle_sim {
    const uint8_t *mask;        /**< 指向外部掩码（存活期内须有效） */
    uint8_t        rows;        /**< 场地行数 */
    uint8_t        cols;        /**< 场地列数 */
    uint16_t       grid_cells;  /**< rows*cols 全格数（cur/nxt 长度，含墙格传导） */
    uint16_t       cell_count;  /**< 有效格数（cells/valid_list 长度） */
    uint8_t       *cells;       /**< 压缩渲染缓冲（行主序过掩码） */
    uint8_t       *cur;         /**< 当前热场（全格下标） */
    uint8_t       *nxt;         /**< 下一 tick 热场（全格下标，漂移双缓冲） */
    uint16_t      *valid_list;  /**< 压缩下标 → 格索引（渲染/质心遍历用） */

    /* 配置副本（create 时定型；0 已回落默认） */
    uint16_t tick_ms;
    uint16_t blow_ms;
    uint16_t relight_ms;
    uint8_t  cooling;
    uint8_t  sparking;
    uint8_t  gust_gain;
    uint8_t  gust_decay;
    uint8_t  flicker;
    float    orient_lsb;    /**< 竖直换向死区 g（0 回落 CANDLE_DEF_ORIENT_LSB） */
    uint8_t  rise_step; /**< 每 tick 活动量爬升（255×tick/relight，≥1） */
    uint8_t  fall_step; /**< 每 tick 活动量衰减（255×tick/blow，≥1） */

    /* 运行态 */
    uint32_t rand;        /**< LCG 状态 */
    uint32_t last_now;    /**< 最近一次 step 的 now */
    uint32_t last_tick;   /**< 上一次热传播 tick 时刻 */
    float    prev_gx;     /**< 上一帧重力 X（阵风差分基线，不参与方向） */
    float    prev_gy;     /**< 上一帧重力 Y */
    uint8_t  ginit;       /**< 重力差分基线已建立标志 */
    uint8_t  seeded;      /**< LCG 已混 now_ms 熵标志 */
    uint8_t  gust;        /**< 阵风强度 0..255 */
    uint8_t  level;       /**< 活动量包络 0..255 */
    uint8_t  state;       /**< candle_state_t */
    uint8_t  flick;       /**< 本 tick 全局亮度因子 0..255（255=不压暗） */
    uint8_t  root_top;    /**< 竖直换向结果：0 = 屏底根部，1 = 屏顶根部 */

    /* 观测（render 刷新，info 读出） */
    uint16_t heat_max;
    uint16_t lit_count;
    uint16_t cx_q8;
    uint16_t cy_q8;
    uint32_t ticks;
    uint16_t blow_count;
    uint16_t light_count;
};

/**
 * @brief        LCG 伪随机（16 位输出，与 snake/life 同参数）
 * @param[in]    *s 指向对象
 * @return       0..32767
 */
static uint16_t candle_rand(struct candle_sim *s)
{
    s->rand = s->rand * 1103515245u + 12345u;
    return (uint16_t)((s->rand >> 16) & 0x7FFFu);
}

/**
 * @brief        0..255 均匀随机（candle_rand 右移 7 位压到 8 位）
 * @param[in]    *s 指向对象
 * @return       0..255
 */
static uint8_t candle_rand8(struct candle_sim *s)
{
    return (uint8_t)(candle_rand(s) >> 7);
}

/**
 * @brief        0..n-1 均匀随机
 * @param[in]    *s 指向对象
 * @param[in]    n 上界（>0）
 * @return       0..n-1
 */
static uint16_t candle_rand_n(struct candle_sim *s, uint16_t n)
{
    if (n == 0u)
    {
        return 0u;
    }
    return (uint16_t)(candle_rand(s) % n);
}

/**
 * @brief        qsub8 饱和减（Fire2012 语义）
 * @param[in]    a 被减数
 * @param[in]    b 减数
 * @return       0..255
 */
static uint8_t qsub8(uint8_t a, uint16_t b)
{
    return (a > b) ? (uint8_t)(a - b) : 0u;
}

/**
 * @brief        qadd8 饱和加（Fire2012 语义）
 * @param[in]    a 加数
 * @param[in]    b 加数
 * @return       0..255
 */
static uint8_t qadd8(uint8_t a, uint16_t b)
{
    uint16_t v = (uint16_t)a + b;
    return (v > 255u) ? 255u : (uint8_t)v;
}

/**
 * @brief        浮点绝对值（不引 <math.h>，M0+ 免 libm 依赖）
 * @param[in]    v 输入
 * @return       |v|
 */
static float candle_fabs(float v)
{
    return (v < 0.0f) ? -v : v;
}

/**
 * @brief        热源根行选点（唯一热源，root_top 决定屏底/屏顶）：根部行随机
 *               列起扫，根行全为墙格时向场内回溯 ≤2 行
 * @param[in]    *s 指向对象
 * @param[out]   *er 输出选中点行坐标
 * @param[out]   *ec 输出选中点列坐标
 * @return       1 找到有效根格；0 根部区域无有效格（调用方放弃点火）
 */
static int candle_pick_root(struct candle_sim *s, int *er, int *ec)
{
    int start = (s->root_top != 0u) ? 0 : ((int)s->rows - 1);
    int dir   = (s->root_top != 0u) ? 1 : -1;
    int k;

    for (k = 0; k < 3; k++) /* 根行 + 向场内回溯 ≤2 行（rows ≥ 3，create 已保证不越界） */
    {
        int      r  = start + dir * k;
        uint16_t c0 = candle_rand_n(s, s->cols);
        uint16_t j;

        for (j = 0u; j < s->cols; j++)
        {
            uint16_t c = (uint16_t)((c0 + j) % s->cols);

            if (s->mask[(uint16_t)r * s->cols + c] != 0u)
            {
                *er = r;
                *ec = (int)c;
                return 1;
            }
        }
    }
    return 0;
}

/**
 * @brief        每 tick 热传播（Fire2012 三步管线 + 包络/阵风收尾）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void candle_tick(struct candle_sim *s)
{
    uint8_t  jitter_p;
    uint16_t i;

    /* ---- 包络先行：LIT 爬升 / EXT 衰减（归零 → 全清转 OUT，跳过管线） ---- */
    if (s->state == CANDLE_STATE_LIT)
    {
        uint16_t lv = (uint16_t)s->level + s->rise_step;
        s->level = (lv > 255u) ? 255u : (uint8_t)lv;
    }
    else if (s->state == CANDLE_STATE_EXTINGUISH)
    {
        s->level = (s->level > s->fall_step) ? (uint8_t)(s->level - s->fall_step) : 0u;
        if (s->level == 0u)
        {
            s->state = CANDLE_STATE_OUT;
            (void)memset(s->cur, 0, s->grid_cells);
            (void)memset(s->nxt, 0, s->grid_cells);
            s->flick = 255u;
            s->gust  = (uint8_t)((uint16_t)s->gust * (100u - s->gust_decay) / 100u);
            return;
        }
    }
    else /* CANDLE_STATE_OUT：场恒 0，只维持阵风衰减 */
    {
        s->gust = (uint8_t)((uint16_t)s->gust * (100u - s->gust_decay) / 100u);
        return;
    }

    /* ---- ① Cooling：随机降温（Fire2012 原式 rand(0,cooling+2)）+ 阵风附加 ---- */
    for (i = 0u; i < s->grid_cells; i++)
    {
        uint16_t draw = (uint16_t)(candle_rand8(s) % (uint16_t)(s->cooling + 2u)) +
                        (uint16_t)(s->gust >> 4);
        s->cur[i] = qsub8(s->cur[i], draw);
    }

    /* ---- ② Drift & Diffuse：cur(冷后) → nxt，再换缓冲（方向 root_top 决定：屏底→屏顶 或 屏顶→屏底） ---- */
    jitter_p = (uint8_t)(64u + (uint16_t)(s->gust >> 2)); /* 64/256=1/4 静置，阵风满 ≈1/2 */
    for (i = 0u; i < s->grid_cells; i++)
    {
        int      r   = (int)(i / s->cols);
        int      c   = (int)(i % s->cols);
        int      dir = (s->root_top != 0u) ? -1 : 1; /* 来向 = 根部一侧（屏底根部取下方，屏顶根部取上方） */
        int      s1r = r + dir;      /* 来向 1 步 */
        int      s1c = c;
        int      s2r = r + dir * 2;      /* 来向 2 步（权重 2/3） */
        int      s2c = c;
        uint16_t d1;
        uint16_t d2;

        if ((s1r < 0) || (s1r >= (int)s->rows))
        {
            s1r = r;               /* 出界回退自身 = Fire2012 对根行不入环的边界语义 */
        }
        if ((s2r < 0) || (s2r >= (int)s->rows))
        {
            s2r = r;
        }

        /* 横向扩散抖动：列向 ±1（火舌摆动 + 打散竖直走样；基率极低保稳定） */
        if (candle_rand8(s) < jitter_p)
        {
            s1c += (candle_rand8(s) < 128u) ? 1 : -1;
            if ((s1c < 0) || (s1c >= (int)s->cols))
            {
                s1c = c;
            }
        }
        if (candle_rand8(s) < jitter_p)
        {
            s2c += (candle_rand8(s) < 128u) ? 1 : -1;
            if ((s2c < 0) || (s2c >= (int)s->cols))
            {
                s2c = c;
            }
        }

        d1 = s->cur[(uint16_t)s1r * s->cols + (uint16_t)s1c];
        d2 = s->cur[(uint16_t)s2r * s->cols + (uint16_t)s2c];
        s->nxt[i] = (uint8_t)((d1 + 2u * d2) / 3u); /* 原版 (heat[k-1]+2×heat[k-2])/3 */
    }
    {
        uint8_t *tmp = s->cur;
        s->cur = s->nxt;
        s->nxt = tmp;
    }

    /* ---- 吹熄线性淡出（EXT：heat×level>>8，与包络同步收敛到黑） ---- */
    if (s->state == CANDLE_STATE_EXTINGUISH)
    {
        for (i = 0u; i < s->grid_cells; i++)
        {
            s->cur[i] = (uint8_t)(((uint16_t)s->cur[i] * s->level) >> 8);
        }
    }

    /* ---- ③ Sparks：热源根行（root_top 决定屏底/屏顶）随机列点火，火焰只从根部长出 ---- */
    if (s->state == CANDLE_STATE_LIT)
    {
        uint16_t spark_eff = ((uint16_t)s->sparking * s->level) >> 8;
        if (candle_rand8(s) < spark_eff)
        {
            int er = 0;
            int ec = 0;

            if (candle_pick_root(s, &er, &ec) != 0)
            {
                uint16_t idx = (uint16_t)er * s->cols + (uint16_t)ec;
                s->cur[idx] = qadd8(s->cur[idx],
                                    (uint16_t)(160u + candle_rand_n(s, 96u)));
            }
        }
    }

    /* ---- 收尾：全局烛光抖动 + 阵风衰减 + tick 计数 ---- */
    s->flick = (uint8_t)(255u - candle_rand_n(s, (uint16_t)(s->flicker + (s->gust >> 2))));
    s->gust  = (uint8_t)((uint16_t)s->gust * (100u - s->gust_decay) / 100u);
    s->ticks++;
}

/**
 * @brief        刷新 0..63 亮度等级缓冲（热量 + 烛光抖动）并累计观测
 * @param[in]    *s 指向对象
 * @return       无
 */
static void candle_render(struct candle_sim *s)
{
    uint32_t total = 0u;
    uint32_t accx  = 0u;
    uint32_t accy  = 0u;
    uint16_t hmax  = 0u;
    uint16_t lit   = 0u;
    uint16_t n;

    for (n = 0u; n < s->cell_count; n++)
    {
        uint16_t cell = s->valid_list[n];
        uint8_t  h    = s->cur[cell];
        uint16_t out  = h;
        uint8_t  level;

        if (h > hmax)
        {
            hmax = h;
        }
        if ((out != 0u) && (s->flick < 255u))
        {
            out = (out * s->flick) >> 8;
        }
        level = (uint8_t)((out * PILL_BRIGHTNESS_MAX + 127u) / 255u);
        if (level != 0u)
        {
            uint16_t r = (uint16_t)(cell / s->cols);
            uint16_t c = (uint16_t)(cell % s->cols);
            lit++;
            total += level;
            accx  += (uint32_t)level * c;
            accy  += (uint32_t)level * r;
        }
        s->cells[n] = level;
    }
    s->heat_max  = hmax;
    s->lit_count = lit;
    if (total != 0u)
    {
        s->cx_q8 = (uint16_t)((accx << 8) / total);
        s->cy_q8 = (uint16_t)((accy << 8) / total);
    }
    else
    {
        s->cx_q8 = 0u;
        s->cy_q8 = 0u;
    }
}

/**
 * @}
 */

candle_sim_t *candle_sim_create(const candle_config_t *cfg, uint32_t seed)
{
    struct candle_sim *s;
    uint16_t i;
    uint16_t n = 0u;

    if ((cfg == NULL) || (cfg->mask == NULL) || (cfg->rows < 3u) || (cfg->cols < 3u))
    {
        return NULL;
    }

    s = (struct candle_sim *)calloc(1u, sizeof(struct candle_sim));
    if (s == NULL)
    {
        return NULL;
    }
    s->mask       = cfg->mask;
    s->rows       = cfg->rows;
    s->cols       = cfg->cols;
    s->grid_cells = (uint16_t)(cfg->rows * cfg->cols);
    s->cell_count = 0u;
    for (i = 0u; i < s->grid_cells; i++)
    {
        if (cfg->mask[i] != 0u)
        {
            s->cell_count++;
        }
    }
    if (s->cell_count < 4u)
    {
        candle_sim_destroy(s);
        return NULL;
    }

    /* 配置副本（0 回落默认） */
    s->tick_ms    = (cfg->tick_ms != 0u) ? cfg->tick_ms : (uint16_t)CANDLE_DEF_TICK_MS;
    s->blow_ms    = (cfg->blow_ms != 0u) ? cfg->blow_ms : (uint16_t)CANDLE_DEF_BLOW_MS;
    s->relight_ms = (cfg->relight_ms != 0u) ? cfg->relight_ms : (uint16_t)CANDLE_DEF_RELIGHT_MS;
    s->cooling    = (cfg->cooling != 0u) ? cfg->cooling : (uint8_t)CANDLE_DEF_COOLING;
    s->sparking   = (cfg->sparking != 0u) ? cfg->sparking : (uint8_t)CANDLE_DEF_SPARKING;
    s->gust_gain  = (cfg->gust_gain != 0u) ? cfg->gust_gain : (uint8_t)CANDLE_DEF_GUST_GAIN;
    s->gust_decay = (cfg->gust_decay != 0u) ? cfg->gust_decay : (uint8_t)CANDLE_DEF_GUST_DECAY;
    s->flicker    = (cfg->flicker != 0u) ? cfg->flicker : (uint8_t)CANDLE_DEF_FLICKER;
    if (s->gust_decay > 90u)
    {
        s->gust_decay = 90u; /* 防 100% 瞬零（100 允许但 90 以内更平滑） */
    }
    s->orient_lsb = (cfg->orient_lsb > 0.0f) ? cfg->orient_lsb : CANDLE_DEF_ORIENT_LSB;
    {
        uint16_t rise = (uint16_t)(((uint32_t)255u * s->tick_ms) / s->relight_ms);
        uint16_t fall = (uint16_t)(((uint32_t)255u * s->tick_ms) / s->blow_ms);
        s->rise_step = (rise != 0u) ? (uint8_t)((rise > 255u) ? 255u : rise) : 1u;
        s->fall_step = (fall != 0u) ? (uint8_t)((fall > 255u) ? 255u : fall) : 1u;
    }

    /* 运行态初值：出生即稳燃、阵风/烛光无扰动（根部默认屏底，首个 step 按竖直重力换向） */
    s->rand      = (seed != 0u) ? seed : 1u;
    s->state     = CANDLE_STATE_LIT;
    s->level     = 255u;
    s->flick     = 255u;
    s->last_tick = 0u;

    /* 资源分配（半成品失败即整体回收） */
    s->cells      = (uint8_t *)malloc(s->cell_count);
    s->cur        = (uint8_t *)calloc(1u, s->grid_cells);
    s->nxt        = (uint8_t *)calloc(1u, s->grid_cells);
    s->valid_list = (uint16_t *)malloc(s->cell_count * sizeof(uint16_t));
    if ((s->cells == NULL) || (s->cur == NULL) || (s->nxt == NULL) || (s->valid_list == NULL))
    {
        candle_sim_destroy(s);
        return NULL;
    }
    for (i = 0u; i < s->cell_count; i++)
    {
        s->cells[i] = 0u;
    }

    /* 压缩映射（行主序过掩码 = ADR-A2 显示总线同序） */
    for (i = 0u; i < s->grid_cells; i++)
    {
        if (s->mask[i] != 0u)
        {
            s->valid_list[n] = i;
            n++;
        }
    }
    return s;
}

void candle_sim_destroy(candle_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    free(sim->cells);
    free(sim->cur);
    free(sim->nxt);
    free(sim->valid_list);
    free(sim);
}

void candle_sim_app(candle_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    if (sim->state == CANDLE_STATE_LIT)
    {
        sim->state = CANDLE_STATE_EXTINGUISH; /* 轻摇 = 吹熄（线性淡出到黑） */
        sim->blow_count++;
    }
    else
    {
        sim->state = CANDLE_STATE_LIT;        /* 轻摇 = 复燃（从当前活动量爬升） */
        sim->light_count++;
    }
}

void candle_sim_step(candle_sim_t *sim, float gx, float gy, uint32_t now_ms)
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
    }

    /* 竖直重力换向（1.3.0）：只看竖直分量 gy 的符号，±orient_lsb 死区外两态
     * 切换（> +lsb → 屏底根部；< −lsb → 屏顶根部），带内保持原向（横持/斜持/
     * 手抖不抖动）；水平分量 gx 不参与（只感应竖直方向）。换向瞬间 |Δg|≈2g
     * → 下方阵风自然激荡，旧端热场自然冷却、新端火花起势 —— 视觉上火焰
     * “摆过去”而非硬切。 */
    if (gy < -sim->orient_lsb)
    {
        sim->root_top = 1u;
    }
    else if (gy > sim->orient_lsb)
    {
        sim->root_top = 0u;
    }

    /* 阵风：|Δg| 扣 0.08g 死区后按 gust_gain 累加（压掉静置噪声泵入）。
     * 重力观测用途之一（之二 = 上方竖直换向）；gx 仅参与本差分。 */
    if (sim->ginit != 0u)
    {
        float d = candle_fabs(gx - sim->prev_gx) + candle_fabs(gy - sim->prev_gy);
        if (d > CANDLE_GUST_THR)
        {
            float   imp = (d - CANDLE_GUST_THR) * (float)sim->gust_gain;
            uint16_t v;
            if (imp > 255.0f)
            {
                imp = 255.0f;
            }
            v = (uint16_t)sim->gust + (uint16_t)imp;
            sim->gust = (v > 255u) ? 255u : (uint8_t)v;
        }
    }
    else
    {
        sim->ginit = 1u;
    }
    sim->prev_gx = gx;
    sim->prev_gy = gy;

    if ((uint32_t)(now_ms - sim->last_tick) >= sim->tick_ms)
    {
        sim->last_tick = now_ms; /* 单次推进（长间隔不补票，火焰不快进） */
        candle_tick(sim);
    }
    candle_render(sim);
}

const uint8_t *candle_sim_cells(const candle_sim_t *sim)
{
    if (sim == NULL)
    {
        return NULL;
    }
    return sim->cells;
}

void candle_sim_info(const candle_sim_t *sim, candle_info_t *out)
{
    if ((sim == NULL) || (out == NULL))
    {
        return;
    }
    out->state       = sim->state;
    out->level       = sim->level;
    out->gust        = sim->gust;
    out->heat_max    = sim->heat_max;
    out->lit_count   = sim->lit_count;
    out->cx_q8       = sim->cx_q8;
    out->cy_q8       = sim->cy_q8;
    out->ticks       = sim->ticks;
    out->blow_count  = sim->blow_count;
    out->light_count = sim->light_count;
    out->root_top    = sim->root_top;
}
