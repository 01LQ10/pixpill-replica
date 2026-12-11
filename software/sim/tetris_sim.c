/**
 * @file      tetris_sim.c
 * @brief     可移植俄罗斯方块游戏核心源文件（6×14 场地，倾角操纵，无自动重力）
 * @version   1.4.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P12：状态机 + 7 种四连块 + 消行闪烁 + 分数渲染）
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>二轮整改：删自动重力（下倾 = 唯一落格动力），上倾沿 = 旋转；
 *                                                   修消行后卡死（FLASH 只塌落一次并回 RUNNING）；渲染走 cell_map 压缩
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>放慢操纵、新块闪烁准备、消行后无支撑组件下落
 * <tr><td>2026/10/19  <td>1.3.0    <td>PixPill  <td>修级联消行延迟识别：塌落后补满的新行不再等下一块锁定 ——
 *                                                   collapse 在 settle 后重扫满行，有则再进 FLASH 级联闪烁；
 *                                                   row_full 前移与 lock_piece 共用；
 *                                                   settle 改逐格重力（沙粒式）：旧版按四连通组件整体下落，
 *                                                   与已支撑块侧向相邻的悬空格被并入组件停在半空致补行丢失
 * <tr><td>2026/10/19  <td>1.4.0    <td>PixPill  <td>取消悬空掉落，恢复原版消行逻辑（用户定稿）：删行后上方整体
 *                                                   下移、悬空块保持悬空 —— settle_components 与级联重扫入
 *                                                   恢复区（行内容下移不改“满”状态，无 settle 则级联不可能触发）
 * </table>
 */

/*
 * tetris_sim.c — L1 可移植核心（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 实现要点：
 *   - 位图约定：uint16 位号 i = r*4+c（r0 在低 4 位），位 1 = 占用；位运算扫 4×4 包围盒；
 *   - 旋转：顺时针 90° 即 rot+1（无踢墙——受阻不转，由 valid() 判定）；
 *   - 操纵：无自动重力 —— 左/右倾固定慢速移动，下倾保持软降且倾角越大越快，
 *     上倾沿旋转并受冷却限速，平放静止；
 *   - 生命周期：STANDBY → start（restart+出块）→ READY 闪烁准备 → RUNNING →
 *     [FLASH 消行闪烁 → 整行塌落（上方整体下移）→ READY] → SCORE → IDLE；
 *   - 消行：满行快闪后逐行删除，上方整体下移（原版逻辑：悬空块保持悬空不落）；
 *   - 渲染：18×6 场景坐标经 cell_map（pill_cell_map()）压缩写入 cells[96]；
 *   - 分数 = 消行数（99 封顶），SCORE/IDLE 用 pill_digits 躺平渲染（与蛇共用布局）。
 * 允许 include：本模块头 + pill_digits.h + <stdlib.h> + <string.h> + <stddef.h>。
 */
#include "tetris_sim.h"
#include "pill_digits.h"
#include "pill_brightness.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ---- 内置默认（tetris_config_t 传 0 时回落；固件侧数值在 pill_config.h） ---- */
#define TETRIS_DEF_SOFT_MS      300u
#define TETRIS_DEF_SOFT_MIN_MS  60u
#define TETRIS_DEF_MOVE_MS      300u
#define TETRIS_DEF_ROTATE_MS    500u
#define TETRIS_DEF_TILT_LSB     4096
#define TETRIS_DEF_AXIS_RATIO   3u
#define TETRIS_DEF_READY_MS     600u
#define TETRIS_DEF_READY_BLINK_MS 100u
#define TETRIS_DEF_FLASH_MS     200u
#define TETRIS_DEF_SCORE_MS     2000u
#define TETRIS_DEF_BLINK_MS     250u

#define TETRIS_SCREEN_ROWS 18u /**< 屏行数（几何固定） */
#define TETRIS_SCREEN_COLS 6u  /**< 屏列数（几何固定） */
#define TETRIS_FLASH_BLINK_MS 100u /**< 消行闪烁亮灭周期 */
#define TETRIS_PIECE_LIT 48u  /**< 活动块亮度（对应原 8-bit PWM≈160，锁定块全亮） */
#define TETRIS_LEVEL_LINES 10u /**< 每消 N 行升一档（仅 info.level 展示用） */
#define TETRIS_CELL_INVALID 0xFFFFu /**< cell_map 中无效格（墙）标记 */

/* 方向码（read_dir 输出 / last_dir 记忆） */
#define DIR_NONE  0u
#define DIR_LEFT  1u
#define DIR_RIGHT 2u
#define DIR_UP    3u
#define DIR_DOWN  4u

/**
 * @brief  7 种四连块 × 4 旋转态（位号 i = r*4+c，r0 在低 4 位）
 *         I：横/竖双态；O 不随旋转变化；S/Z 只有两个互异态。
 */
static const uint16_t s_pieces[7u][4u] = {
    {0x00F0u, 0x4444u, 0x0F00u, 0x1111u}, /* I */
    {0x0066u, 0x0066u, 0x0066u, 0x0066u}, /* O */
    {0x0072u, 0x0262u, 0x0270u, 0x0232u}, /* T */
    {0x0036u, 0x0231u, 0x0036u, 0x0231u}, /* S */
    {0x0063u, 0x0132u, 0x0063u, 0x0132u}, /* Z */
    {0x0071u, 0x0226u, 0x0470u, 0x0322u}, /* J */
    {0x0074u, 0x0622u, 0x0170u, 0x0223u}  /* L */
};

/** @brief 出生列偏移（6 列场地上取水平居中：3 宽块 x=1、I 横 x=1、O x=2） */
static const int8_t s_spawn_x[7u] = {1, 2, 1, 1, 1, 1, 1};

struct tetris_sim
{
    tetris_config_t cfg;                  /**< 参数表（已归一，无 0 字段） */
    uint8_t  cells[TETRIS_SCREEN_ROWS * TETRIS_SCREEN_COLS]; /**< 帧缓冲 */
    uint8_t  grid[TETRIS_FIELD_H][TETRIS_FIELD_W]; /**< 锁定场（0 空 / 1 占） */
    uint8_t  state;   /**< TETRIS_STATE_* */
    uint8_t  lines;   /**< 消行数（99 封顶） */
    uint8_t  level;   /**< 关卡 = lines / 10（仅信息展示，无自动重力不影响节拍） */
    uint8_t  kind;    /**< 活动块种类 0..6 */
    uint8_t  rot;     /**< 活动块旋转态 0..3 */
    int8_t   x;       /**< 活动块列（场地坐标） */
    int8_t   y;       /**< 活动块行（场地坐标） */
    uint8_t  seeded;  /**< 熵已混入标志 */
    uint8_t  last_dir;/**< 上帧方向 DIR_* */
    uint32_t rand;    /**< LCG 状态 */
    uint32_t seed;    /**< 创建种子 */
    uint32_t phase_start; /**< 当前阶段起始时刻 */
    uint32_t move_at;     /**< 上次左右移动时刻 */
    uint32_t rotate_at;   /**< 上次上倾旋转时刻 */
    uint32_t soft_at;     /**< 上次软降时刻 */
    uint32_t last_now;    /**< 最近一次 step 的 now */
};

/**
 * @brief        LCG 伪随机（16 位输出，与 snake/dice 同参）
 * @param[in]    *s 指向对象
 * @return       0..32767
 */
static uint16_t tetris_rand(struct tetris_sim *s)
{
    s->rand = s->rand * 1103515245u + 12345u;
    return (uint16_t)((s->rand >> 16) & 0x7FFFu);
}

/**
 * @brief        判定指定种类/旋转/位置是否合法（四界不越界、不与锁定块重叠）
 * @param[in]    *s 指向对象
 * @param[in]    kind 种类 0..6
 * @param[in]    rot 旋转态 0..3
 * @param[in]    x 列基准（场地坐标，块包围盒左列）
 * @param[in]    y 行基准（场地坐标）
 * @return       1 合法；0 受阻
 */
static uint8_t valid(const struct tetris_sim *s, uint8_t kind, uint8_t rot,
                     int8_t x, int8_t y)
{
    uint16_t bits = s_pieces[kind][rot];
    uint8_t  i;

    for (i = 0u; i < 16u; i++)
    {
        if ((bits & (uint16_t)(1u << i)) != 0u)
        {
            int8_t c = (int8_t)(x + (int8_t)(i & 3u));
            int8_t r = (int8_t)(y + (int8_t)(i >> 2));

            if ((c < 0) || (c >= (int8_t)TETRIS_FIELD_W) ||
                (r < 0) || (r >= (int8_t)TETRIS_FIELD_H))
            {
                return 0u;
            }
            if (s->grid[r][c] != 0u)
            {
                return 0u;
            }
        }
    }
    return 1u;
}

/**
 * @brief        出生一个方块（种类随机；出生被挡 = 堆顶 → SCORE，否则进入 READY）
 * @param[in]    *s 指向对象
 * @return       无
 */
static void spawn(struct tetris_sim *s)
{
    uint8_t kind = (uint8_t)(tetris_rand(s) % 7u);

    s->kind = kind;
    s->rot  = 0u;
    s->x    = s_spawn_x[kind];
    s->y    = 0;
    if (valid(s, kind, 0u, s->x, s->y) == 0u)
    {
        s->state       = TETRIS_STATE_SCORE;
        s->phase_start = s->last_now;
    }
    else
    {
        s->state       = TETRIS_STATE_READY;
        s->phase_start = s->last_now;
        s->move_at     = s->last_now;
        s->soft_at     = s->last_now;
        s->rotate_at   = s->last_now - s->cfg.rotate_ms;
    }
}

/**
 * @brief        下落一格（受阻返回 0 且不动）
 * @param[in]    *s 指向对象
 * @return       1 成功；0 受阻
 */
static uint8_t fall(struct tetris_sim *s)
{
    if (valid(s, s->kind, s->rot, s->x, (int8_t)(s->y + 1)) != 0u)
    {
        s->y = (int8_t)(s->y + 1);
        return 1u;
    }
    return 0u;
}

#if 0 /* 2026-10-19 取消悬空掉落（1.4.0）：函数休眠保留，恢复 = 删本行与配对 #endif */
/**
 * @brief        将消行后无支撑的格子逐格重力沉降至支撑处（沙粒式）
 * @param[in]    *s 指向对象
 * @return       无
 * @note 自下而上扫描，每轮每格至多下移一格，循环至稳定；下落判定只看“下方
 *       是否为空”，与连通性无关。2026-10-19 修复：旧版按四连通组件整体下落，
 *       与已支撑块侧向相邻（同排相邻）的悬空格会被并入其组件而停在半空，
 *       导致悬空格补不满新行、级联消行丢失。
 */
static void settle_components(struct tetris_sim *s)
{
    uint8_t moved;

    do
    {
        int32_t r;

        moved = 0u;
        for (r = (int32_t)TETRIS_FIELD_H - 2; r >= 0; r--)
        {
            uint8_t c;

            for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
            {
                if ((s->grid[r][c] != 0u) && (s->grid[r + 1][c] == 0u))
                {
                    s->grid[r + 1][c] = 1u;
                    s->grid[r][c]     = 0u;
                    moved             = 1u;
                }
            }
        }
    } while (moved != 0u);
}
#endif /* 悬空掉落恢复区 */

/**
 * @brief        判定整行是否满
 * @param[in]    *s 指向对象
 * @param[in]    r 场地行
 * @return       1 满；0 未满
 */
static uint8_t row_full(const struct tetris_sim *s, uint8_t r)
{
    uint8_t c;

    for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
    {
        if (s->grid[r][c] == 0u)
        {
            return 0u;
        }
    }
    return 1u;
}

/**
 * @brief        锁定活动块 → 扫满行：有满行进 FLASH，否则出块并进入 READY
 * @param[in]    *s 指向对象
 * @return       无
 */
static void lock_piece(struct tetris_sim *s)
{
    uint16_t bits = s_pieces[s->kind][s->rot];
    uint8_t  i;
    uint8_t  any_full = 0u;
    uint8_t  r;

    for (i = 0u; i < 16u; i++)
    {
        if ((bits & (uint16_t)(1u << i)) != 0u)
        {
            uint8_t rr = (uint8_t)(s->y + (int8_t)(i >> 2));
            uint8_t cc = (uint8_t)(s->x + (int8_t)(i & 3u));

            s->grid[rr][cc] = 1u;
        }
    }
    for (r = 0u; r < (uint8_t)TETRIS_FIELD_H; r++)
    {
        if (row_full(s, r) != 0u)
        {
            any_full = 1u;
            break;
        }
    }
    if (any_full != 0u)
    {
        s->state       = TETRIS_STATE_FLASH;
        s->phase_start = s->last_now;
    }
    else
    {
        spawn(s);
    }
}

/**
 * @brief        塌落消行（逐行删除、上方整体下移并沉降组件），记分/升级，随后出块
 * @param[in]    *s 指向对象
 * @return       无
 */
static void collapse(struct tetris_sim *s)
{
    int32_t r = (int32_t)TETRIS_FIELD_H;
    uint8_t cleared = 0u;

    while (r > 0)
    {
        uint8_t c;
        uint8_t full = 1u;

        r--;
        for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
        {
            if (s->grid[r][c] == 0u)
            {
                full = 0u;
                break;
            }
        }
        if (full != 0u)
        {
            uint8_t rr;

            cleared++;
            for (rr = (uint8_t)r; rr > 0u; rr--)
            {
                for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
                {
                    s->grid[rr][c] = s->grid[rr - 1u][c];
                }
            }
            for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
            {
                s->grid[0][c] = 0u;
            }
            r++; /* 上方新移入的行需重扫 */
        }
    }
    if (cleared > 0u)
    {
        uint16_t nl = (uint16_t)s->lines + cleared;

        if (nl > 99u)
        {
            nl = 99u;
        }
        s->lines = (uint8_t)nl;
        s->level = (uint8_t)(s->lines / TETRIS_LEVEL_LINES); /* 仅 info 展示，无自动重力 */

        /* ---- 悬空掉落 + 级联消行恢复区（2026-10-19 取消，恢复原版逻辑）：
         * 消行后令无支撑组件下落（settle_components，在本文件 #if 0 区休眠）
         * 并重扫补满的新行。取消后删行即上方整体下移、悬空块保持悬空；行
         * 内容下移不改“满”状态，级联数学上不可能触发。恢复方法：放开下方
         * 代码块 + 恢复 r2/chain 局部声明 + 删 settle_components 的 #if 0）：
        settle_components(s);
        for (r2 = 0u; r2 < (uint8_t)TETRIS_FIELD_H; r2++)
        {
            if (row_full(s, r2) != 0u)
            {
                chain = 1u;
                break;
            }
        }
        if (chain != 0u)
        {
            s->state       = TETRIS_STATE_FLASH;
            s->phase_start = s->last_now;
            return;
        }
        ---- 恢复区结束 ---- */
    }
    spawn(s);
}

/**
 * @brief        计算下倾软降间隔（软降速度与倾角幅度成正比）
 * @param[in]    *s 指向对象
 * @param[in]    sy 下倾轴 LSB
 * @return       当前软降间隔（毫秒）
 */
static uint32_t soft_interval(const struct tetris_sim *s, int16_t sy)
{
    uint32_t mag = (sy < 0) ? (uint32_t)-(int32_t)sy : (uint32_t)sy;
    uint32_t threshold = (uint16_t)s->cfg.tilt_lsb;
    uint32_t min_ms = (s->cfg.soft_min_ms < s->cfg.soft_ms) ?
                      s->cfg.soft_min_ms : s->cfg.soft_ms;
    uint32_t interval;

    if (mag <= threshold)
    {
        return s->cfg.soft_ms;
    }
    interval = (s->cfg.soft_ms / mag) * threshold +
               ((s->cfg.soft_ms % mag) * threshold) / mag;
    if (interval < min_ms)
    {
        interval = min_ms;
    }
    return (uint32_t)interval;
}

/**
 * @brief        读取方向（主轴 ≥ 死区；换轴 3/2 迟滞防 45° 抖动换向）
 * @param[in]    *s 指向对象
 * @param[in]    sx X 轴等效 LSB（右正）
 * @param[in]    sy Y 轴等效 LSB（下正）
 * @return       DIR_*
 */
static uint8_t read_dir(const struct tetris_sim *s, int16_t sx, int16_t sy)
{
    int32_t ax = (sx < 0) ? -(int32_t)sx : (int32_t)sx;
    int32_t ay = (sy < 0) ? -(int32_t)sy : (int32_t)sy;
    int32_t thr = s->cfg.tilt_lsb;
    uint8_t horiz;

    if ((ax < thr) && (ay < thr))
    {
        return DIR_NONE;
    }
    if ((s->last_dir == DIR_LEFT) || (s->last_dir == DIR_RIGHT))
    {
        horiz = ((ay * 2) > (ax * (int32_t)s->cfg.axis_ratio)) ? 0u : 1u;
    }
    else if ((s->last_dir == DIR_UP) || (s->last_dir == DIR_DOWN))
    {
        horiz = ((ax * 2) > (ay * (int32_t)s->cfg.axis_ratio)) ? 1u : 0u;
    }
    else
    {
        horiz = (ax >= ay) ? 1u : 0u;
    }
    if (horiz != 0u)
    {
        if (sx >= thr)
        {
            return DIR_RIGHT;
        }
        if (sx <= -thr)
        {
            return DIR_LEFT;
        }
        return DIR_NONE;
    }
    if (sy >= thr)
    {
        return DIR_DOWN;
    }
    if (sy <= -thr)
    {
        return DIR_UP;
    }
    return DIR_NONE;
}

/**
 * @brief        水平移动一步（受阻不动）
 * @param[in]    *s 指向对象
 * @param[in]    dx -1/+1
 * @return       无
 */
static void move_by(struct tetris_sim *s, int8_t dx)
{
    if (valid(s, s->kind, s->rot, (int8_t)(s->x + dx), s->y) != 0u)
    {
        s->x = (int8_t)(s->x + dx);
    }
}

/**
 * @brief        输入处理（方向切换即时走一步 + 方向保持按 move_ms/soft_ms 重复）
 * @param[in]    *s 指向对象
 * @param[in]    dir 本帧方向 DIR_*
 * @param[in]    now 当前时刻
 * @return       无
 * @note 软降触底立即锁定（标准简化：下落受阻即锁）；横移节拍固定不随倾角变化；
 *       上倾旋转按 rotate_ms 限速；无自动重力 —— 平放 = 静止。
 */
static void handle_input(struct tetris_sim *s, uint8_t dir, int16_t sy, uint32_t now)
{
    uint8_t prev = s->last_dir;

    if (dir != prev)
    {
        if (dir == DIR_LEFT)
        {
            move_by(s, (int8_t)-1);
            s->move_at = now;
        }
        else if (dir == DIR_RIGHT)
        {
            move_by(s, (int8_t)1);
            s->move_at = now;
        }
        else if (dir == DIR_DOWN)
        {
            if (fall(s) == 0u)
            {
                lock_piece(s);
            }
            s->soft_at = now;
        }
        else if ((dir == DIR_UP) &&
                 ((uint32_t)(now - s->rotate_at) >= s->cfg.rotate_ms))
        {
            tetris_sim_rotate(s);
            s->rotate_at = now;
        }
    }
    else
    {
        if (((dir == DIR_LEFT) || (dir == DIR_RIGHT)) &&
            ((uint32_t)(now - s->move_at) >= s->cfg.move_ms))
        {
            move_by(s, (dir == DIR_RIGHT) ? (int8_t)1 : (int8_t)-1);
            s->move_at = now;
        }
        if ((dir == DIR_DOWN) &&
            ((uint32_t)(now - s->soft_at) >= soft_interval(s, sy)))
        {
            if (fall(s) == 0u)
            {
                lock_piece(s);
            }
            s->soft_at = now;
        }
    }
    s->last_dir = dir;
}

/**
 * @brief        写一个场景像素到帧缓冲（经 cell_map 压缩；墙格忽略）
 * @param[in]    *s 指向对象
 * @param[in]    r 屏行（18 行场景坐标）
 * @param[in]    c 屏列（6 列场景坐标）
 * @param[in]    v 亮度等级（0 / 48 / 63）
 * @return       无
 */
static void put(struct tetris_sim *s, uint8_t r, uint8_t c, uint8_t v)
{
    uint16_t cell = (uint16_t)r * TETRIS_SCREEN_COLS + c;
    uint16_t idx  = (s->cfg.cell_map != NULL) ? s->cfg.cell_map[cell] : cell;

    if (idx != TETRIS_CELL_INVALID)
    {
        s->cells[idx] = v;
    }
}

/**
 * @brief        渲染一帧到帧缓冲
 * @param[in]    *s 指向对象
 * @return       无
 */
static void render(struct tetris_sim *s)
{
    uint8_t r;
    uint8_t c;

    for (r = 0u; r < (uint8_t)(TETRIS_SCREEN_ROWS * TETRIS_SCREEN_COLS); r++)
    {
        s->cells[r] = 0u;
    }
    switch (s->state)
    {
        case TETRIS_STATE_STANDBY:
        {
            /* 待机屏：空场地 + 静止预览块（T 形在出生位，全亮） */
            uint16_t bits = s_pieces[2u][0u];
            uint8_t  i;

            for (i = 0u; i < 16u; i++)
            {
                if ((bits & (uint16_t)(1u << i)) != 0u)
                {
                    uint8_t rr = (uint8_t)(TETRIS_FIELD_TOP + (i >> 2));
                    uint8_t cc = (uint8_t)(s_spawn_x[2u] + (i & 3u));

                    put(s, rr, cc, PILL_BRIGHTNESS_MAX);
                }
            }
            break;
        }

        case TETRIS_STATE_READY:
        {
            /* 预热：锁定场常亮 + 活动块半周期闪烁（期间可预操纵） */
            uint16_t bits;

            for (r = 0u; r < (uint8_t)TETRIS_FIELD_H; r++)
            {
                for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
                {
                    if (s->grid[r][c] != 0u)
                    {
                        put(s, (uint8_t)(TETRIS_FIELD_TOP + r), c, PILL_BRIGHTNESS_MAX);
                    }
                }
            }
            if ((((s->last_now - s->phase_start) / s->cfg.ready_blink_ms) & 1u) == 0u)
            {
                bits = s_pieces[s->kind][s->rot];
                for (r = 0u; r < 16u; r++)
                {
                    if ((bits & (uint16_t)(1u << r)) != 0u)
                    {
                        uint8_t rr = (uint8_t)(TETRIS_FIELD_TOP + s->y + (int8_t)(r >> 2));
                        uint8_t cc = (uint8_t)(s->x + (int8_t)(r & 3u));

                        put(s, rr, cc, PILL_BRIGHTNESS_MAX);
                    }
                }
            }
            break;
        }

        case TETRIS_STATE_RUNNING:
        {
            uint16_t bits = s_pieces[s->kind][s->rot];
            uint8_t  i;

            for (r = 0u; r < (uint8_t)TETRIS_FIELD_H; r++)
            {
                for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
                {
                    if (s->grid[r][c] != 0u)
                    {
                        put(s, (uint8_t)(TETRIS_FIELD_TOP + r), c, PILL_BRIGHTNESS_MAX);
                    }
                }
            }
            for (i = 0u; i < 16u; i++)
            {
                if ((bits & (uint16_t)(1u << i)) != 0u)
                {
                    uint8_t rr = (uint8_t)(TETRIS_FIELD_TOP + s->y + (int8_t)(i >> 2));
                    uint8_t cc = (uint8_t)(s->x + (int8_t)(i & 3u));

                    put(s, rr, cc, TETRIS_PIECE_LIT);
                }
            }
            break;
        }

        case TETRIS_STATE_FLASH:
        {
            /* 满行 100ms 快闪、非满行常亮；活动块已锁定不再画 */
            uint8_t blink = (uint8_t)(((s->last_now - s->phase_start) /
                                       TETRIS_FLASH_BLINK_MS) & 1u);

            for (r = 0u; r < (uint8_t)TETRIS_FIELD_H; r++)
            {
                uint8_t full = row_full(s, r);

                for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
                {
                    if (s->grid[r][c] != 0u)
                    {
                        uint8_t v = PILL_BRIGHTNESS_MAX;

                        if ((full != 0u) && (blink != 0u))
                        {
                            v = 0u;
                        }
                        put(s, (uint8_t)(TETRIS_FIELD_TOP + r), c, v);
                    }
                }
            }
            break;
        }

        case TETRIS_STATE_SCORE:
        case TETRIS_STATE_IDLE:
        default:
        {
            /* 分数 = 消行数，躺平横屏渲染（共享 pill_digits，经 cell_map 压缩）；IDLE 半周期闪烁 */
            pill_digits_score_draw(s->cells, TETRIS_SCREEN_COLS, s->lines, s->cfg.cell_map);
            if ((s->state == TETRIS_STATE_IDLE) &&
                ((((s->last_now - s->phase_start) / (s->cfg.blink_ms * 2u)) % 2u) != 0u))
            {
                for (r = 0u; r < (uint8_t)(TETRIS_SCREEN_ROWS * TETRIS_SCREEN_COLS); r++)
                {
                    s->cells[r] = 0u; /* 灭半周 */
                }
            }
            break;
        }
    }
}

tetris_sim_t *tetris_sim_create(const tetris_config_t *cfg, uint32_t seed)
{
    struct tetris_sim *s = (struct tetris_sim *)malloc(sizeof(struct tetris_sim));

    if (s == NULL)
    {
        return NULL;
    }
    (void)memset(s, 0, sizeof(struct tetris_sim));
    s->cfg.soft_ms      = ((cfg != NULL) && (cfg->soft_ms != 0u))   ? cfg->soft_ms   : TETRIS_DEF_SOFT_MS;
    s->cfg.soft_min_ms  = ((cfg != NULL) && (cfg->soft_min_ms != 0u)) ? cfg->soft_min_ms : TETRIS_DEF_SOFT_MIN_MS;
    s->cfg.move_ms      = ((cfg != NULL) && (cfg->move_ms != 0u))   ? cfg->move_ms   : TETRIS_DEF_MOVE_MS;
    s->cfg.rotate_ms    = ((cfg != NULL) && (cfg->rotate_ms != 0u)) ? cfg->rotate_ms : TETRIS_DEF_ROTATE_MS;
    s->cfg.tilt_lsb     = ((cfg != NULL) && (cfg->tilt_lsb > 0))    ? cfg->tilt_lsb  : (int16_t)TETRIS_DEF_TILT_LSB;
    s->cfg.axis_ratio   = ((cfg != NULL) && (cfg->axis_ratio != 0u)) ? cfg->axis_ratio : TETRIS_DEF_AXIS_RATIO;
    s->cfg.ready_ms     = ((cfg != NULL) && (cfg->ready_ms != 0u))  ? cfg->ready_ms  : TETRIS_DEF_READY_MS;
    s->cfg.ready_blink_ms = ((cfg != NULL) && (cfg->ready_blink_ms != 0u)) ?
                            cfg->ready_blink_ms : TETRIS_DEF_READY_BLINK_MS;
    s->cfg.flash_ms     = ((cfg != NULL) && (cfg->flash_ms != 0u))  ? cfg->flash_ms  : TETRIS_DEF_FLASH_MS;
    s->cfg.score_ms     = ((cfg != NULL) && (cfg->score_ms != 0u))  ? cfg->score_ms  : TETRIS_DEF_SCORE_MS;
    s->cfg.blink_ms     = ((cfg != NULL) && (cfg->blink_ms != 0u))  ? cfg->blink_ms  : TETRIS_DEF_BLINK_MS;
    s->cfg.cell_map     = (cfg != NULL) ? cfg->cell_map : NULL; /* NULL = 行主序直写（宿主调试） */
    s->seed   = seed;
    s->rand   = seed;
    s->state  = TETRIS_STATE_STANDBY;
    s->last_dir = DIR_NONE;
    render(s);
    return s;
}

void tetris_sim_destroy(tetris_sim_t *sim)
{
    if (sim != NULL)
    {
        free(sim);
    }
}

void tetris_sim_restart(tetris_sim_t *sim)
{
    struct tetris_sim *s;

    if (sim == NULL)
    {
        return;
    }
    s = sim;
    (void)memset(s->grid, 0, sizeof(s->grid));
    s->lines       = 0u;
    s->level       = 0u;
    s->state       = TETRIS_STATE_STANDBY;
    s->phase_start = s->last_now;
    s->last_dir    = DIR_NONE;
    s->move_at     = s->last_now;
    s->soft_at     = s->last_now;
    s->rotate_at   = s->last_now - s->cfg.rotate_ms;
    render(s);
}

void tetris_sim_start(tetris_sim_t *sim)
{
    if (sim == NULL)
    {
        return;
    }
    tetris_sim_restart(sim); /* 清场 → STANDBY */
    spawn(sim);              /* 空场出生必成功 */
    sim->state       = TETRIS_STATE_READY;
    sim->phase_start = sim->last_now;
    render(sim);
}

void tetris_sim_rotate(tetris_sim_t *sim)
{
    struct tetris_sim *s = sim;
    uint8_t nr;

    if (s == NULL)
    {
        return;
    }
    if ((s->state != TETRIS_STATE_RUNNING) && (s->state != TETRIS_STATE_READY))
    {
        return;
    }
    nr = (uint8_t)((s->rot + 1u) & 3u);
    if (valid(s, s->kind, nr, s->x, s->y) != 0u)
    {
        s->rot = nr;
    }
    /* 受阻不转：无踢墙，保持原态（2026-10-17 定稿） */
}

void tetris_sim_step(tetris_sim_t *sim, int16_t sx, int16_t sy, uint32_t now_ms)
{
    struct tetris_sim *s = sim;

    if (s == NULL)
    {
        return;
    }
    s->last_now = now_ms;
    if (s->seeded == 0u)
    {
        s->rand   = s->seed ^ now_ms; /* 首个 step 混入熵 */
        s->seeded = 1u;
        (void)tetris_rand(s);
    }

    switch (s->state)
    {
        case TETRIS_STATE_STANDBY:
            break; /* 等外部 start（轻摇经 pill_sim 分发） */

        case TETRIS_STATE_READY:
        {
            uint8_t dir = read_dir(s, sx, sy);

            if (dir == DIR_DOWN)
            {
                dir = DIR_NONE; /* 预热不软降，防触底出块 */
            }
            handle_input(s, dir, sy, now_ms);
            if ((uint32_t)(now_ms - s->phase_start) >= s->cfg.ready_ms)
            {
                s->state    = TETRIS_STATE_RUNNING; /* 无自动重力：开局后静止待操纵 */
            }
            break;
        }

        case TETRIS_STATE_RUNNING:
        {
            uint8_t dir = read_dir(s, sx, sy);

            /* 无自动重力：下倾软降是唯一落格动力；软降速度仅由下倾幅度决定 */
            handle_input(s, dir, sy, now_ms);
            break;
        }

        case TETRIS_STATE_FLASH:
            if ((uint32_t)(now_ms - s->phase_start) >= s->cfg.flash_ms)
            {
                collapse(s); /* 塌落记分后出块（spawn 受挡转 SCORE） */
            }
            break;

        case TETRIS_STATE_SCORE:
            if ((uint32_t)(now_ms - s->phase_start) >= s->cfg.score_ms)
            {
                s->state       = TETRIS_STATE_IDLE;
                s->phase_start = now_ms;
            }
            break;

        case TETRIS_STATE_IDLE:
        default:
            break; /* 分数闪烁，等轻摇重开 */
    }
    render(s);
}

const uint8_t *tetris_sim_cells(const tetris_sim_t *sim)
{
    if (sim == NULL)
    {
        return NULL;
    }
    return sim->cells;
}

void tetris_sim_info(const tetris_sim_t *sim, tetris_info_t *out)
{
    if ((sim == NULL) || (out == NULL))
    {
        return;
    }
    out->state  = sim->state;
    out->lines  = sim->lines;
    out->level  = sim->level;
    out->px     = sim->x;
    out->py     = sim->y;
    out->prot   = sim->rot;
    out->pkind  = sim->kind;
}

void tetris_sim_debug_fill(tetris_sim_t *sim, uint8_t y, uint8_t cols_mask)
{
    struct tetris_sim *s = sim;
    uint8_t c;

    if ((s == NULL) || (y >= (uint8_t)TETRIS_FIELD_H))
    {
        return;
    }
    for (c = 0u; c < (uint8_t)TETRIS_FIELD_W; c++)
    {
        s->grid[y][c] = ((cols_mask & (uint8_t)(1u << c)) != 0u) ? 1u : 0u;
    }
}
