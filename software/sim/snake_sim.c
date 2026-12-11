/**
 * @file      snake_sim.c
 * @brief     可移植贪吃蛇游戏核心源文件（倾角导航，18×6 胶囊场地）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/16  <td>1.0.0    <td>PixPill  <td>first upload（P9：状态机 + 倾角操纵 + 全环绕 + 3×5 分数字体）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>手势分工整改：新增 STANDBY 待机屏（静态起始蛇形）+ snake_sim_start；restart 改落 STANDBY
 * <tr><td>2026/10/17  <td>1.2.0    <td>PixPill  <td>P13 整改：分数改躺平横屏显示（pill_digits 共享渲染，两数间隔 2 行）
 * <tr><td>2026/10/18  <td>1.3.0    <td>PixPill  <td>方向控制整改（真机二轮反馈：前后来回倾斜咬尾死亡）：禁反向改对照
 *                                                   上次实际移动方向 move_dir（旧护栏对照瞬时 dir 且两分支均不可达，
 *                                                   一个 tick 内换轴连摆两转即可把方向摆成 180° 直接撞进脖子），
 *                                                   do_move 再加兜底夹取 —— 连续两步永不相反，掉头须先转过垂直方向
 * </table>
 */

/*
 * snake_sim.c — L1 可移植核心（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 实现要点：
 *   - 场地：mask 有效格；create 时预计算 每行/每列有效范围（环绕用）与
 *     cell_map（格索引 → 压缩渲染下标，无效格 0xFFFF）；
 *   - 蛇身：环形缓冲（容量 = 有效格数），吃食跳过弹尾（grow 标志一次生效一步）；
 *   - 死亡判定：新蛇头撞自身（尾格若本步让位则豁免）；墙不存在——四向全环绕；
 *   - 操纵：见 snake_sim.h 头注释（主轴死区 + 换轴 3/2 迟滞 + 禁反向 + 平放暂停）；
 *   - 随机：16 位 LCG（1103515245/12345），首个 step 混入 now_ms 熵；
 *   - 渲染：蛇身/食物 255，空格 0；分数用 pill_digits 躺平横屏渲染（两数间隔 2 行）。
 * 允许 include：本模块头 + pill_digits.h + <stdlib.h>（malloc/free）+ <stddef.h>。
 */
#include "snake_sim.h"
#include "pill_digits.h"
#include "pill_brightness.h"

#include <stddef.h>
#include <stdlib.h>

/* ---- 内置默认（snake_config_t 传 0 时回落；固件侧数值在 pill_config.h） ---- */
#define SNAKE_DEF_TICK_MS         400u
#define SNAKE_DEF_TICK_MIN_MS     150u
#define SNAKE_DEF_TICK_STEP_MS    30u
#define SNAKE_DEF_FOODS_PER_LEVEL 4u
#define SNAKE_DEF_TILT_LSB        4096
#define SNAKE_DEF_AXIS_RATIO      3u
#define SNAKE_DEF_FLAT_LSB        2400
#define SNAKE_DEF_READY_MS        1000u
#define SNAKE_DEF_DEATH_MS        600u
#define SNAKE_DEF_SCORE_MS        2000u
#define SNAKE_DEF_FOOD_BLINK_MS   250u

#define SNAKE_BODY_BLINK_MS       150u  /**< READY 蛇身闪烁半周期 */
#define SNAKE_DEATH_BLINK_MS      100u  /**< 死亡快闪半周期（death_ms 内 3 亮 3 灭） */
#define SNAKE_SCORE_DIGITS        2u    /**< 分数显示位数（99 封顶） */

/* 方向编码：0=上 1=下 2=左 3=右（反向 = ^1） */
#define SNAKE_DIR_UP    0u
#define SNAKE_DIR_DOWN  1u
#define SNAKE_DIR_LEFT  2u
#define SNAKE_DIR_RIGHT 3u
#define SNAKE_DIR_OPPOSITE(d) ((uint8_t)((d) ^ 1u))

#define SNAKE_CELL_INVALID 0xFFFFu /**< cell_map 中无效格（墙）标记 */

/**
 * @defgroup snake_sim_private_driver snake sim private driver
 * @brief 文件内私有数据与辅助函数
 * @{
 */

/**
 * @brief  贪吃蛇对象实际结构体定义（对外不透明）
 */
struct snake_sim {
    const uint8_t *mask;            /**< 指向外部掩码（存活期内须有效） */
    uint8_t        rows;            /**< 场地行数 */
    uint8_t        cols;            /**< 场地列数 */
    uint16_t       cap;             /**< 环形缓冲容量 = 有效格数 */
    uint16_t       cell_count;      /**< 有效格数（cells 缓冲长度） */
    uint8_t       *cells;           /**< 压缩渲染缓冲（行主序过掩码） */
    uint8_t       *body;            /**< 蛇身环形缓冲（存格索引 r*cols+c） */
    uint16_t       head;            /**< 环形下标：蛇头 */
    uint16_t       tail;            /**< 环形下标：蛇尾 */
    uint8_t       *row_first;       /**< 每行首个有效列 */
    uint8_t       *row_last;        /**< 每行末个有效列 */
    uint8_t       *col_first;       /**< 每列首个有效行 */
    uint8_t       *col_last;        /**< 每列末个有效行 */
    uint16_t      *cell_map;        /**< 格索引 → cells 下标（无效格 = SNAKE_CELL_INVALID） */
    uint16_t      *valid_list;      /**< 全部有效格索引表（食物随机取样用） */

    /* 配置副本（create 时定型） */
    uint16_t tick_ms;
    uint16_t tick_min_ms;
    uint16_t tick_step_ms;
    uint8_t  foods_per_level;
    uint16_t tilt_lsb;
    uint8_t  axis_ratio;
    uint16_t flat_lsb;
    uint32_t ready_ms;
    uint32_t death_ms;
    uint32_t score_ms;
    uint16_t food_blink_ms;

    /* 运行态 */
    uint8_t  state;       /**< SNAKE_STATE_* */
    uint8_t  dir;         /**< 当前方向（SNAKE_DIR_*，采样可改，下个 tick 生效） */
    uint8_t  move_dir;    /**< 上次实际移动方向（禁反向对照基准：dir 不得与之相反） */
    uint8_t  grow;        /**< 本步吃食标志（生效 = 本步免弹尾） */
    uint8_t  score;       /**< 分数（显示 99 封顶，计数到 99 停止） */
    uint8_t  food_r;      /**< 食物行 */
    uint8_t  food_c;      /**< 食物列 */
    uint32_t phase_start; /**< 当前阶段起点（READY/DEAD/SCORE/IDLE 用） */
    uint32_t last_tick;   /**< RUNNING 上一 tick 时刻 */
    uint32_t last_now;    /**< 最近一次 step 的 now（restart 时间基线） */
    uint32_t rand;        /**< LCG 状态 */
    uint8_t  seeded;      /**< 熵已混入标志 */
};

/**
 * @brief        LCG 伪随机（16 位输出）
 * @param[in]    *s 指向对象
 * @return       0..32767
 */
static uint16_t snake_rand(struct snake_sim *s)
{
    s->rand = s->rand * 1103515245u + 12345u;
    return (uint16_t)((s->rand >> 16) & 0x7FFFu);
}

/**
 * @brief        查询格索引是否被蛇身占用
 * @param[in]    *s 指向对象
 * @param[in]    cell 格索引
 * @return       1 占用；0 空闲
 */
static uint8_t occupied(const struct snake_sim *s, uint16_t cell)
{
    uint16_t i = s->tail;

    for (;;)
    {
        if (s->body[i] == cell)
        {
            return 1u;
        }
        if (i == s->head)
        {
            break;
        }
        i = (uint16_t)((i + 1u) % s->cap);
    }
    return 0u;
}

/**
 * @brief        播放一格食物（随机空格；无空格 = 满屏获胜 → 转分数显示）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void spawn_food(struct snake_sim *s)
{
    uint32_t tries = 0u;
    uint16_t cand = s->valid_list[snake_rand(s) % s->cell_count];

    while (occupied(s, cand) && (tries < 64u))
    {
        cand = s->valid_list[snake_rand(s) % s->cell_count];
        tries++;
    }
    if (occupied(s, cand))
    {
        uint16_t i;

        for (i = 0u; i < s->cell_count; i++)
        {
            if (occupied(s, s->valid_list[i]) == 0u)
            {
                cand = s->valid_list[i];
                break;
            }
        }
        if (occupied(s, cand))
        {
            /* 实际不可达（cap = cell_count 时长度不可能先满）：获胜收尾 */
            s->state       = SNAKE_STATE_SCORE;
            s->phase_start = s->last_now;
            return;
        }
    }
    s->food_r = (uint8_t)(cand / s->cols);
    s->food_c = (uint8_t)(cand % s->cols);
}

/**
 * @brief        倾角 → 方向采样（主轴死区 + 换轴 3/2 迟滞 + 禁反向对照上次移动方向）
 * @param[in]    *s 指向对象
 * @param[in]    sx X 轴 LSB（右为正）
 * @param[in]    sy Y 轴 LSB（下为正）
 * @return       无（直接改 s->dir，于下个 tick 生效）
 * @note 禁反向对照 move_dir（上次实际移动方向）而非瞬时 dir：dir 在一个 tick
 *       内可经换轴连摆两转（如 下→侧→上），按 dir 判会放过 180° 反向，下个
 *       tick 蛇头直接撞进自己的脖子（非尾蛇身格）→ 咬尾死亡（真机二轮反馈）。
 *       同轴符号翻转本就被换轴条件挡住；此处拦截的是“绕行换轴后的直接反向”。
 */
static void sample_dir(struct snake_sim *s, int16_t sx, int16_t sy)
{
    int32_t ax = sx;
    int32_t ay = sy;

    if (ax < 0)
    {
        ax = -ax;
    }
    if (ay < 0)
    {
        ay = -ay;
    }

    if ((s->dir == SNAKE_DIR_LEFT) || (s->dir == SNAKE_DIR_RIGHT))
    {
        /* 当前水平：换竖轴须 ay > ax×ratio/2 且过死区（45° 斜置不抖动） */
        if ((ay > (ax * (int32_t)s->axis_ratio) / 2) && (ay >= (int32_t)s->tilt_lsb))
        {
            uint8_t nd = (sy > 0) ? SNAKE_DIR_DOWN : SNAKE_DIR_UP;

            if (nd != SNAKE_DIR_OPPOSITE(s->move_dir)) /* 禁反向：对照上次实际移动方向 */
            {
                s->dir = nd;
            }
        }
    }
    else
    {
        /* 当前竖直：换横轴须 ax > ay×ratio/2 且过死区 */
        if ((ax > (ay * (int32_t)s->axis_ratio) / 2) && (ax >= (int32_t)s->tilt_lsb))
        {
            uint8_t nd = (sx > 0) ? SNAKE_DIR_RIGHT : SNAKE_DIR_LEFT;

            if (nd != SNAKE_DIR_OPPOSITE(s->move_dir)) /* 禁反向：对照上次实际移动方向 */
            {
                s->dir = nd;
            }
        }
    }
}

/**
 * @brief        执行一步移动（环绕 + 自撞判定 + 吃食/提速）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void do_move(struct snake_sim *s)
{
    uint16_t head_cell = s->body[s->head];
    uint16_t tail_cell = s->body[s->tail];
    uint8_t  r         = (uint8_t)(head_cell / s->cols);
    uint8_t  c         = (uint8_t)(head_cell % s->cols);
    uint8_t  nr        = r;
    uint8_t  nc        = c;
    uint16_t ncell;

    /* 禁反向兜底：待决方向不得与上次实际移动方向相反（采样层已拦，此处防御，
     * 保证连续两步永不 180° —— 蛇咬尾死亡的唯一几何成因） */
    if (s->dir == SNAKE_DIR_OPPOSITE(s->move_dir))
    {
        s->dir = s->move_dir;
    }
    s->move_dir = s->dir; /* 本步实际移动方向 */

    /* 下一格：越界/圆角墙 → 同线有效格尽头互绕（全环绕，掩码内无需再查 mask） */
    switch (s->dir)
    {
        case SNAKE_DIR_UP:
            nr = (r == s->col_first[c]) ? s->col_last[c] : (uint8_t)(r - 1u);
            break;
        case SNAKE_DIR_DOWN:
            nr = (r == s->col_last[c]) ? s->col_first[c] : (uint8_t)(r + 1u);
            break;
        case SNAKE_DIR_LEFT:
            nc = (c == s->row_first[r]) ? s->row_last[r] : (uint8_t)(c - 1u);
            break;
        default: /* SNAKE_DIR_RIGHT */
            nc = (c == s->row_last[r]) ? s->row_first[r] : (uint8_t)(c + 1u);
            break;
    }
    ncell = (uint16_t)nr * s->cols + nc;

    /* 自撞：尾格若本步将让位（未在成长）则豁免 */
    if (occupied(s, ncell) != 0u)
    {
        if ((ncell == tail_cell) && (s->grow == 0u))
        {
            /* 合法：尾巴本步移走后该格空出 */
        }
        else
        {
            s->state       = SNAKE_STATE_DEAD;
            s->phase_start = s->last_now;
            return;
        }
    }

    /* 推进蛇头 */
    s->head = (uint16_t)((s->head + 1u) % s->cap);
    s->body[s->head] = ncell;

    if (ncell == ((uint16_t)s->food_r * s->cols + s->food_c))
    {
        /* 吃食：本步免弹尾（长一节）、计分与提速 */
        s->grow = 1u;
        if (s->score < 99u)
        {
            s->score++;
        }
        if (((s->score % s->foods_per_level) == 0u) && (s->tick_ms > s->tick_min_ms))
        {
            s->tick_ms = (uint16_t)(s->tick_ms - s->tick_step_ms);
            if (s->tick_ms < s->tick_min_ms)
            {
                s->tick_ms = s->tick_min_ms;
            }
        }
        spawn_food(s); /* 可能转 SCORE（满屏获胜） */
    }

    if (s->grow != 0u)
    {
        s->grow = 0u;
    }
    else
    {
        s->tail = (uint16_t)((s->tail + 1u) % s->cap);
    }
}

/**
 * @brief        渲染当前状态到压缩缓冲（蛇身/食物/分数点阵）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void render(struct snake_sim *s)
{
    uint16_t i;
    uint16_t idx;

    for (i = 0u; i < s->cell_count; i++)
    {
        s->cells[i] = 0u;
    }

    switch (s->state)
    {
        case SNAKE_STATE_STANDBY:
            /* 待机屏：静态起始蛇形（蛇身+食物常亮，无限等待轻摇开局） */
            for (i = s->tail;; i = (uint16_t)((i + 1u) % s->cap))
            {
                idx = s->cell_map[s->body[i]];
                if (idx != SNAKE_CELL_INVALID)
                {
                    s->cells[idx] = PILL_BRIGHTNESS_MAX;
                }
                if (i == s->head)
                {
                    break;
                }
            }
            idx = s->cell_map[(uint16_t)s->food_r * s->cols + s->food_c];
            if (idx != SNAKE_CELL_INVALID)
            {
                s->cells[idx] = PILL_BRIGHTNESS_MAX;
            }
            break;

        case SNAKE_STATE_READY:
            /* 蛇身 150ms 闪烁，食物常亮 */
            if ((((s->last_now - s->phase_start) / SNAKE_BODY_BLINK_MS) % 2u) == 0u)
            {
                for (i = s->tail;; i = (uint16_t)((i + 1u) % s->cap))
                {
                    idx = s->cell_map[s->body[i]];
                    if (idx != SNAKE_CELL_INVALID)
                    {
                        s->cells[idx] = PILL_BRIGHTNESS_MAX;
                    }
                    if (i == s->head)
                    {
                        break;
                    }
                }
            }
            idx = s->cell_map[(uint16_t)s->food_r * s->cols + s->food_c];
            if (idx != SNAKE_CELL_INVALID)
            {
                s->cells[idx] = PILL_BRIGHTNESS_MAX;
            }
            break;

        case SNAKE_STATE_RUNNING:
            for (i = s->tail;; i = (uint16_t)((i + 1u) % s->cap))
            {
                idx = s->cell_map[s->body[i]];
                if (idx != SNAKE_CELL_INVALID)
                {
                    s->cells[idx] = PILL_BRIGHTNESS_MAX;
                }
                if (i == s->head)
                {
                    break;
                }
            }
            if (((s->last_now / s->food_blink_ms) % 2u) == 0u)
            {
                idx = s->cell_map[(uint16_t)s->food_r * s->cols + s->food_c];
                if (idx != SNAKE_CELL_INVALID)
                {
                    s->cells[idx] = PILL_BRIGHTNESS_MAX;
                }
            }
            break;

        case SNAKE_STATE_DEAD:
            /* 100ms 快闪三亮三灭后熄灭 */
            if ((((s->last_now - s->phase_start) / SNAKE_DEATH_BLINK_MS) % 2u) == 0u)
            {
                for (i = s->tail;; i = (uint16_t)((i + 1u) % s->cap))
                {
                    idx = s->cell_map[s->body[i]];
                    if (idx != SNAKE_CELL_INVALID)
                    {
                        s->cells[idx] = PILL_BRIGHTNESS_MAX;
                    }
                    if (i == s->head)
                    {
                        break;
                    }
                }
            }
            break;

        case SNAKE_STATE_SCORE:
        case SNAKE_STATE_IDLE:
        default:
        {
            /* 分数躺平横屏渲染（个位行5-7 / 十位行10-12，列0-4，共享 pill_digits）；
             * IDLE 以 2×blink 半周期闪烁 */
            if ((s->state == SNAKE_STATE_IDLE) &&
                ((((s->last_now - s->phase_start) / (s->food_blink_ms * 2u)) % 2u) != 0u))
            {
                break; /* 灭半周：整屏黑 */
            }
            pill_digits_score_draw(s->cells, s->cols, (uint16_t)s->score, s->cell_map);
            break;
        }
    }
}

/**
 * @}
 */

snake_sim_t *snake_sim_create(const snake_config_t *cfg, uint32_t seed)
{
    struct snake_sim *s;
    uint16_t i;
    uint16_t r;
    uint8_t  c;

    if ((cfg == NULL) || (cfg->mask == NULL) || (cfg->rows < 6u) || (cfg->cols < 3u))
    {
        return NULL; /* 防御：分数点阵需行 ≥5、起始蛇长需行宽 ≥3 */
    }

    s = (struct snake_sim *)calloc(1u, sizeof(struct snake_sim));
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
        snake_sim_destroy(s);
        return NULL;
    }
    s->cap = s->cell_count;

    /* 配置副本（0 回落默认；下限夹取） */
    s->tick_ms         = (cfg->tick_ms != 0u) ? cfg->tick_ms : (uint16_t)SNAKE_DEF_TICK_MS;
    s->tick_min_ms     = (cfg->tick_min_ms != 0u) ? cfg->tick_min_ms : (uint16_t)SNAKE_DEF_TICK_MIN_MS;
    s->tick_step_ms    = (cfg->tick_step_ms != 0u) ? cfg->tick_step_ms : (uint16_t)SNAKE_DEF_TICK_STEP_MS;
    s->foods_per_level = (cfg->foods_per_level != 0u) ? cfg->foods_per_level : (uint8_t)SNAKE_DEF_FOODS_PER_LEVEL;
    s->tilt_lsb        = (cfg->tilt_lsb != 0u) ? cfg->tilt_lsb : (uint16_t)SNAKE_DEF_TILT_LSB;
    s->axis_ratio      = (cfg->axis_ratio != 0u) ? cfg->axis_ratio : (uint8_t)SNAKE_DEF_AXIS_RATIO;
    s->flat_lsb        = (cfg->flat_lsb != 0u) ? cfg->flat_lsb : (uint16_t)SNAKE_DEF_FLAT_LSB;
    s->ready_ms        = (cfg->ready_ms != 0u) ? cfg->ready_ms : SNAKE_DEF_READY_MS;
    s->death_ms        = (cfg->death_ms != 0u) ? cfg->death_ms : SNAKE_DEF_DEATH_MS;
    s->score_ms        = (cfg->score_ms != 0u) ? cfg->score_ms : SNAKE_DEF_SCORE_MS;
    s->food_blink_ms   = (cfg->food_blink_ms != 0u) ? cfg->food_blink_ms : (uint16_t)SNAKE_DEF_FOOD_BLINK_MS;
    if (s->tick_min_ms > s->tick_ms)
    {
        s->tick_min_ms = s->tick_ms;
    }
    s->rand = seed;

    /* 资源分配（半成品失败即整体回收） */
    s->cells      = (uint8_t *)malloc(s->cell_count);
    s->body       = (uint8_t *)malloc(s->cap);
    s->row_first  = (uint8_t *)malloc(cfg->rows);
    s->row_last   = (uint8_t *)malloc(cfg->rows);
    s->col_first  = (uint8_t *)malloc(cfg->cols);
    s->col_last   = (uint8_t *)malloc(cfg->cols);
    s->cell_map   = (uint16_t *)malloc((size_t)cfg->rows * cfg->cols * sizeof(uint16_t));
    s->valid_list = (uint16_t *)malloc(s->cell_count * sizeof(uint16_t));
    if ((s->cells == NULL) || (s->body == NULL) || (s->row_first == NULL) ||
        (s->row_last == NULL) || (s->col_first == NULL) || (s->col_last == NULL) ||
        (s->cell_map == NULL) || (s->valid_list == NULL))
    {
        snake_sim_destroy(s);
        return NULL;
    }

    /* 有效格表 / 压缩映射（行主序过掩码 = ADR-A2 显示总线同序） */
    {
        uint16_t n = 0u;

        for (r = 0u; r < cfg->rows; r++)
        {
            s->row_first[r] = 0xFFu;
            s->row_last[r]  = 0u;
            for (c = 0u; c < cfg->cols; c++)
            {
                uint16_t cell = (uint16_t)r * cfg->cols + c;

                if (cfg->mask[cell] == 0u)
                {
                    s->cell_map[cell] = SNAKE_CELL_INVALID;
                    continue;
                }
                s->cell_map[cell]  = n;
                s->valid_list[n]   = cell;
                n++;
                if (s->row_first[r] == 0xFFu)
                {
                    s->row_first[r] = c;
                }
                s->row_last[r] = c;
            }
        }
        for (c = 0u; c < cfg->cols; c++)
        {
            s->col_first[c] = 0xFFu;
            s->col_last[c]  = 0u;
            for (r = 0u; r < cfg->rows; r++)
            {
                uint16_t cell = (uint16_t)r * cfg->cols + c;

                if (cfg->mask[cell] == 0u)
                {
                    continue;
                }
                if (s->col_first[c] == 0xFFu)
                {
                    s->col_first[c] = (uint8_t)r;
                }
                s->col_last[c] = (uint8_t)r;
            }
        }
    }

    snake_sim_restart(s);
    return s;
}

void snake_sim_destroy(snake_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    free(sim->cells);
    free(sim->body);
    free(sim->row_first);
    free(sim->row_last);
    free(sim->col_first);
    free(sim->col_last);
    free(sim->cell_map);
    free(sim->valid_list);
    free(sim);
}

void snake_sim_restart(snake_sim_t *sim)
{
    uint8_t r;
    uint8_t f;
    uint8_t rr;

    if (sim == NULL)
    {
        return;
    }

    /* 起始行：默认中行；不足 3 格时向上找首个 ≥3 格的行（健壮性兜底） */
    r = (uint8_t)(sim->rows / 2u);
    f = sim->row_first[r];
    /* 全墙行 row_first = 0xFF 会令宽度减法回绕，先判 0xFF 再比宽度 */
    if ((f == 0xFFu) || ((uint16_t)(sim->row_last[r] - f + 1u) < 3u))
    {
        for (rr = 0u; rr < sim->rows; rr++)
        {
            if ((sim->row_first[rr] != 0xFFu) &&
                ((uint16_t)(sim->row_last[rr] - sim->row_first[rr] + 1u) >= 3u))
            {
                r = rr;
                break;
            }
        }
        f = sim->row_first[r];
    }

    sim->tail        = 0u;
    sim->head        = 2u;
    sim->body[0]     = (uint16_t)r * sim->cols + f;
    sim->body[1]     = (uint16_t)r * sim->cols + (uint8_t)(f + 1u);
    sim->body[2]     = (uint16_t)r * sim->cols + (uint8_t)(f + 2u);
    sim->dir         = SNAKE_DIR_RIGHT;
    sim->move_dir    = sim->dir;
    sim->grow        = 0u;
    sim->score       = 0u;
    sim->state       = SNAKE_STATE_STANDBY; /* 进模式/restart 停在待机屏，不自动开局 */
    sim->phase_start = sim->last_now;
    sim->last_tick   = sim->last_now;
    spawn_food(sim);
    render(sim); /* 立即出帧：restart 后 cells 即为待机屏有效画面（宿主自检 T1 直接可读） */
}

void snake_sim_start(snake_sim_t *sim)
{
    snake_sim_restart(sim);
    if (sim != NULL)
    {
        sim->state = SNAKE_STATE_READY; /* 待机/死相位 + 轻摇：直达 READY 预热 */
    }
}

void snake_sim_step(snake_sim_t *sim, int16_t sx, int16_t sy, uint32_t now_ms)
{
    int32_t mag;

    if (sim == NULL)
    {
        return;
    }
    sim->last_now = now_ms;
    if (sim->seeded == 0u)
    {
        sim->rand  = sim->rand ^ (now_ms * 2654435761u); /* 首帧混入熵：每次上电食物序列不同 */
        sim->seeded = 1u;
    }

    {
        int32_t ax = sx;
        int32_t ay = sy;

        if (ax < 0)
        {
            ax = -ax;
        }
        if (ay < 0)
        {
            ay = -ay;
        }
        mag = ax + ay;
    }

    switch (sim->state)
    {
        case SNAKE_STATE_STANDBY:
            break; /* 待机屏：不计时不操纵，等外部 snake_sim_start（轻摇由 pill_sim 分发） */

        case SNAKE_STATE_READY:
            if (mag < (int32_t)sim->flat_lsb)
            {
                break; /* 平放：预热倒计时冻结 */
            }
            sample_dir(sim, sx, sy);
            if ((uint32_t)(now_ms - sim->phase_start) >= sim->ready_ms)
            {
                sim->state     = SNAKE_STATE_RUNNING;
                sim->last_tick = now_ms;
            }
            break;

        case SNAKE_STATE_RUNNING:
            if (mag < (int32_t)sim->flat_lsb)
            {
                break; /* 平放：游戏时钟冻结（食物继续闪烁） */
            }
            sample_dir(sim, sx, sy);
            if ((uint32_t)(now_ms - sim->last_tick) >= sim->tick_ms)
            {
                sim->last_tick = now_ms;
                do_move(sim);
            }
            break;

        case SNAKE_STATE_DEAD:
            if ((uint32_t)(now_ms - sim->phase_start) >= sim->death_ms)
            {
                sim->state       = SNAKE_STATE_SCORE;
                sim->phase_start = now_ms;
            }
            break;

        case SNAKE_STATE_SCORE:
            if ((uint32_t)(now_ms - sim->phase_start) >= sim->score_ms)
            {
                sim->state       = SNAKE_STATE_IDLE;
                sim->phase_start = now_ms;
            }
            break;

        case SNAKE_STATE_IDLE:
        default:
            break; /* 等待外部 snake_sim_start（轻摇重开由 pill_sim 分发） */
    }

    render(sim);
}

const uint8_t *snake_sim_cells(const snake_sim_t *sim)
{
    if (sim == NULL)
    {
        return NULL;
    }
    return sim->cells;
}

void snake_sim_info(const snake_sim_t *sim, snake_info_t *out)
{
    uint16_t cell;

    if ((sim == NULL) || (out == NULL))
    {
        return;
    }
    cell        = sim->body[sim->head];
    out->state  = sim->state;
    out->head_r = (uint8_t)(cell / sim->cols);
    out->head_c = (uint8_t)(cell % sim->cols);
    out->length = (uint8_t)(((sim->head + sim->cap - sim->tail) % sim->cap) + 1u);
    out->score  = sim->score;
    out->dir    = sim->dir;
    out->food_r = sim->food_r;
    out->food_c = sim->food_c;
}
