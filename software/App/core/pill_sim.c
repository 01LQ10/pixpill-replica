/**
 * @file      pill_sim.c
 * @brief     模拟引擎封装源文件（沙/液/蛇/骰子/方块/生命/蜡烛七引擎 + 模式管理）
 * @version   1.12.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P3 落地：双引擎常驻 + cells 统一输出 + 原版帧节拍公式
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>P9 落地：snake_sim 第三引擎 + 三模式循环 + 死亡摇动重开
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>P10 落地：life_sim 第四引擎 + 四模式循环；进蛇/进生命均开新局（补 P9 定稿缺口）
 * <tr><td>2026/10/16  <td>1.4.0    <td>PixPill  <td>手势分工整改：新增 pill_sim_app_action；重摇永远切模式（删死亡拦截）；生命帧 20ms 修摇不动
 * <tr><td>2026/10/17  <td>1.5.0    <td>PixPill  <td>P11/P12：新增 dice_sim + tetris_sim 六模式循环（沙→液→蛇→骰子→方块→生命）；轻摇分发骰子掷骰/方块开局
 * <tr><td>2026/10/17  <td>1.6.0    <td>PixPill  <td>内存整改（用户定稿）：六引擎常驻改单模式驻留——toggle 先销毁旧模式资源（沙含拓扑）再创建新模式；堆峰值 ~4.9KB→~1.7KB，修 8KB RAM 堆耗尽导致的 [app] init FAIL
 * <tr><td>2026/10/17  <td>1.7.0    <td>PixPill  <td>三轮整改（用户定稿）：骰子/方块接入 pill_cell_map 压缩渲染（修屏上错位）；方块删自动重力、上倾=旋转（轻摇只管开局/重开）；
 *                                                   pill_digits 修渲染截断（PILL_DIGIT_H/W 上限笔误，蛇分数错乱）
 * <tr><td>2026/10/18  <td>1.8.0    <td>PixPill  <td>P13 落地：新增 candle_sim 第七引擎，插液↔蛇间（沙→液→蜡烛→蛇→骰子→方块→生命）；轻摇分发吹熄/复燃
 * <tr><td>2026/10/18  <td>1.9.0    <td>PixPill  <td>蜡烛真机一轮反馈：适配 candle_sim 1.1.0（删倾斜跟随 → 配置去 lean_gain，方向固定屏底根部）
 * <tr><td>2026/10/18  <td>1.10.0   <td>PixPill  <td>蜡烛竖直重力感应：适配 candle_sim 1.3.0（配置新增 orient_lsb 换向死区）
 * <tr><td>2026/10/19  <td>1.11.0   <td>PixPill  <td>亮度双通道：新增 pill_sim_mode_is_graded（分级模式 = 液/蜡烛）
 * <tr><td>2026/10/19  <td>1.12.0   <td>PixPill  <td>循环顺序调整（用户定稿）：方块↔骰子互换 → 沙→液→蜡烛→蛇→方块→骰子→生命；
 *                                                   新增 pill_sim_set_mode（开机恢复存档模式，单模式驻留同策略）
 * </table>
 */

/*
 * pill_sim.c — L3 纯逻辑（规则 R3：零 HAL/BSP，时间参数注入）
 *
 * 资源策略（2026-10-17 内存整改，用户定稿，取代原 ADR-A5“六引擎常驻”）：
 * 单模式驻留 —— init 只创建默认模式引擎；toggle = mode_leave（销毁旧模式资源，
 * 沙模式连拓扑 pill_sand_topology_free 一并释放）→ mode_enter（创建新模式）。
 * 堆峰值 = 单模式最大占用（沙：拓扑 ~1.4KB + 引擎 ~0.25KB ≈ 1.7KB），8KB RAM
 * 与 newlib stdout 缓冲（~1.3KB，printf 懒分配）共存有 ~2.4KB 余量；修
 * “六引擎常驻 ~4.9KB + printf 缓冲 > 堆上限 5520B”导致的 [app] init FAIL。
 * 创建失败仅 PILL_LOG 不停机：引擎 NULL 时 step 冻结上帧画面，可再摇走。
 *
 * step 输出统一刷新到内部 96 字节帧缓冲（ADR-A2 显示总线）：
 *   - 液体：gx/gy × gravity_scale(1.4) 喂引擎，density（浮点）按 mask
 *     保留 0..255 密度物理量，仅在输出时量化为 0..63 显示等级；
 *   - 沙：  sy→g_row（向下为正）、sx→g_col（向右为正）喂引擎，占用/速度
 *     非 0 即亮到 63（原版 setPWMAll(0xff) + ledOn/Off，速度不影响亮度）；
 *   - 蛇：  sx/sy LSB 直喂状态机，now_ms 驱动内部 tick/阶段计时，
 *     snake_sim_cells() 已同压缩序输出 0/63，逐字节拷贝即可；
 *   - 骰子：不消费重力，now_ms 驱动翻面/定格，同上拷贝；
 *   - 方块：sx/sy LSB 喂操纵（死区/迟滞在 L1 内），now_ms 驱动重力/阶段计时，同上拷贝；
 *   - 生命：不消费重力（全自动演化），now_ms 驱动代推进，同上拷贝；
 *   - 蜡烛：gx/gy 仅喂阵风（Fire2012 热场，方向固定屏底根部、不随重力倾斜），
 *     now_ms 驱动内部 40ms 热传播 tick，cells 已按同一压缩序输出。
 *
 * 帧节拍（原版公式，PILL_SAND_DELAY_MS 宏）：
 *   - 液体返回 0 = 尽力而为（原版无延时）；
 *   - 沙返回 100000/(tilt+500) 夹取 [20,200]ms，tilt = |sx|+|sy| 取自
 *     本帧观测（step 时记录）；
 *   - 蛇/骰子/方块/生命/蜡烛返回各自 FRAME_MS（均 20ms 输入采样帧——摇动检测每
 *     主循环只喂一次，帧距须远小于 620ms 窗口；蛇 tick、方块重力、生命代、
 *     蜡烛热传播都在 L1 内按 now_ms 自计时，不受影响）。
 *
 * 手势分工（2026-10-16 整改，2026-10-17 扩展，2026-10-18 扩展）：toggle = 重摇分发口（永远切模式），
 * app_action = 轻摇分发口（蛇开局重开、生命重播、骰子掷骰、方块开局重开、蜡烛吹熄/复燃）。
 * 允许 include：sim/ 的 L1 头文件 + pill_config.h + 本模块头。
 */
#include "pill_sim.h"
#include "pill_config.h"
#include "pill_geometry.h"
#include "pill_brightness.h"
#include "liquid_sim.h"
#include "sand_sim.h"
#include "snake_sim.h"
#include "dice_sim.h"
#include "tetris_sim.h"
#include "life_sim.h"
#include "candle_sim.h"
#include <stddef.h>

#define PILL_SIM_PARTICLE_NUM  16u  /**< 液体粒子数（与原版 LiquidSim(…,16) 一致） */
#define PILL_SIM_SAND_NUM      32u  /**< 沙粒子数（与原版 SandSim(…,32) 一致） */

static liquid_sim_t    *s_liquid;   /**< 液体引擎句柄（仅液体模式驻留） */
static sand_sim_t      *s_sand;     /**< 沙引擎句柄（仅沙模式驻留） */
static snake_sim_t     *s_snake;    /**< 贪吃蛇句柄（仅蛇模式驻留，进模式即新局） */
static dice_sim_t      *s_dice;     /**< 骰子句柄（仅骰子模式驻留，进模式即新鲜熵选面） */
static tetris_sim_t    *s_tetris;   /**< 方块句柄（仅方块模式驻留，进模式即待机屏） */
static life_sim_t      *s_life;     /**< 生命游戏句柄（仅生命模式驻留，进模式即播新种） */
static candle_sim_t    *s_candle;   /**< 蜡烛句柄（仅蜡烛模式驻留，进模式即点燃） */
static sand_topology_t *s_topo;     /**< 沙拓扑（随沙模式进出创建/释放，~1.4KB 大头） */
static pill_mode_t      s_mode;     /**< 当前模式 */
static uint8_t          s_ready;    /**< init 成功标志 */

static uint8_t  s_cells[PILL_LED_COUNT]; /**< 内部帧缓冲（cells 总线出口） */
static float    s_density[PILL_ROWS * PILL_COLS]; /**< 密度压缩临时场（432B，静态避免大栈） */
static uint32_t s_tilt;                  /**< 本帧 tilt = |sx|+|sy|（沙节拍计算用） */

/**
 * @brief      退出模式：销毁该模式持有的全部资源（单模式驻留）
 * @param[in]    mode 要退出的模式
 * @return     无
 * @note 句柄为空时为幂等空操作；沙模式先毁引擎（内嵌拓扑拷贝）再释放拓扑本体
 */
static void mode_leave(pill_mode_t mode)
{
    if (mode == PILL_MODE_LIQUID)
    {
        if (s_liquid != NULL)
        {
            liquid_sim_destroy(s_liquid);
            s_liquid = NULL;
        }
    }
    else if (mode == PILL_MODE_SAND)
    {
        if (s_sand != NULL)
        {
            sand_sim_destroy(s_sand); /* 先毁引擎（其内嵌拓扑按值拷贝），再释放拓扑本体 */
            s_sand = NULL;
        }
        if (s_topo != NULL)
        {
            pill_sand_topology_free(s_topo);
            s_topo = NULL;
        }
    }
    else if (mode == PILL_MODE_SNAKE)
    {
        if (s_snake != NULL)
        {
            snake_sim_destroy(s_snake);
            s_snake = NULL;
        }
    }
    else if (mode == PILL_MODE_DICE)
    {
        if (s_dice != NULL)
        {
            dice_sim_destroy(s_dice);
            s_dice = NULL;
        }
    }
    else if (mode == PILL_MODE_TETRIS)
    {
        if (s_tetris != NULL)
        {
            tetris_sim_destroy(s_tetris);
            s_tetris = NULL;
        }
    }
    else if (mode == PILL_MODE_CANDLE)
    {
        if (s_candle != NULL)
        {
            candle_sim_destroy(s_candle);
            s_candle = NULL;
        }
    }
    else
    {
        if (s_life != NULL)
        {
            life_sim_destroy(s_life);
            s_life = NULL;
        }
    }
}

/**
 * @brief      进入模式：创建该模式资源（与旧“进模式必开新局”语义一致：
 *             create 即重置/待机屏/播新种/新鲜熵选面）
 * @param[in]    mode 要进入的模式
 * @return     0 成功；1 失败（已 PILL_LOG 报出失败引擎名，句柄保持 NULL）
 */
static uint8_t mode_enter(pill_mode_t mode)
{
    if (mode == PILL_MODE_LIQUID)
    {
        liquid_config_t cfg;

        cfg.params       = liquid_params_default();
        cfg.geom         = pill_liquid_geometry();
        cfg.particle_num = PILL_SIM_PARTICLE_NUM;
        s_liquid = liquid_sim_create(&cfg);
        if (s_liquid == NULL)
        {
            PILL_LOG("[sim] liquid create fail\r\n");
            return 1;
        }
    }
    else if (mode == PILL_MODE_SAND)
    {
        s_topo = pill_sand_topology_build(); /* 重建拓扑（~1.4KB，构建 <1ms，切换无感） */
        if (s_topo == NULL)
        {
            PILL_LOG("[sim] sand topology build fail\r\n");
            return 1;
        }
        s_sand = sand_sim_create(s_topo, PILL_SIM_SAND_NUM);
        if (s_sand == NULL)
        {
            pill_sand_topology_free(s_topo);
            s_topo = NULL;
            PILL_LOG("[sim] sand create fail\r\n");
            return 1;
        }
    }
    else if (mode == PILL_MODE_SNAKE)
    {
        snake_config_t   scfg;
        const liquid_geometry_t *geom = pill_liquid_geometry();

        scfg.mask            = geom->mask;
        scfg.rows            = (uint8_t)geom->rows;
        scfg.cols            = (uint8_t)geom->cols;
        scfg.tick_ms         = PILL_SNAKE_TICK_MS;
        scfg.tick_min_ms     = PILL_SNAKE_TICK_MIN_MS;
        scfg.tick_step_ms    = PILL_SNAKE_TICK_STEP_MS;
        scfg.foods_per_level = PILL_SNAKE_FOODS_PER_LEVEL;
        scfg.tilt_lsb        = PILL_SNAKE_TILT_LSB;
        scfg.axis_ratio      = PILL_SNAKE_AXIS_RATIO;
        scfg.flat_lsb        = PILL_SNAKE_FLAT_LSB;
        scfg.ready_ms        = PILL_SNAKE_READY_MS;
        scfg.death_ms        = PILL_SNAKE_DEATH_MS;
        scfg.score_ms        = PILL_SNAKE_SCORE_MS;
        scfg.food_blink_ms   = PILL_SNAKE_FOOD_BLINK_MS;
        s_snake = snake_sim_create(&scfg, 0xC0DECAFEu); /* 进蛇 = 新局待机屏（create 即 STANDBY） */
        if (s_snake == NULL)
        {
            PILL_LOG("[sim] snake create fail\r\n");
            return 1;
        }
    }
    else if (mode == PILL_MODE_DICE)
    {
        dice_config_t dcfg;

        dcfg.roll_ms  = PILL_DICE_ROLL_MS;
        dcfg.face_ms  = PILL_DICE_FACE_MS;
        dcfg.cell_map = pill_cell_map(); /* 18×6 → 96 压缩映射（修骰面屏上错位） */
        s_dice = dice_sim_create(&dcfg, 0xD1CECAFEu); /* 进骰子 = 首帧新鲜熵选一面（pending） */
        if (s_dice == NULL)
        {
            PILL_LOG("[sim] dice create fail\r\n");
            return 1;
        }
    }
    else if (mode == PILL_MODE_TETRIS)
    {
        tetris_config_t tcfg;

        tcfg.soft_ms      = PILL_TETRIS_SOFT_MS;
        tcfg.soft_min_ms  = PILL_TETRIS_SOFT_MIN_MS;
        tcfg.move_ms      = PILL_TETRIS_MOVE_MS;
        tcfg.rotate_ms    = PILL_TETRIS_ROTATE_MS;
        tcfg.tilt_lsb     = PILL_TETRIS_TILT_LSB;
        tcfg.axis_ratio   = PILL_TETRIS_AXIS_RATIO;
        tcfg.ready_ms     = PILL_TETRIS_READY_MS;
        tcfg.ready_blink_ms = PILL_TETRIS_READY_BLINK_MS;
        tcfg.flash_ms     = PILL_TETRIS_FLASH_MS;
        tcfg.score_ms     = PILL_TETRIS_SCORE_MS;
        tcfg.blink_ms     = PILL_TETRIS_BLINK_MS;
        tcfg.cell_map     = pill_cell_map(); /* 18×6 → 96 压缩映射（修方块屏上错位） */
        s_tetris = tetris_sim_create(&tcfg, 0x7E7B0A5u); /* 进方块 = STANDBY 待机屏（create 即 STANDBY） */
        if (s_tetris == NULL)
        {
            PILL_LOG("[sim] tetris create fail\r\n");
            return 1;
        }
    }
    else if (mode == PILL_MODE_CANDLE)
    {
        candle_config_t ccfg;
        const liquid_geometry_t *geom = pill_liquid_geometry();

        ccfg.mask       = geom->mask;
        ccfg.rows       = (uint8_t)geom->rows;
        ccfg.cols       = (uint8_t)geom->cols;
        ccfg.tick_ms    = PILL_CANDLE_TICK_MS;
        ccfg.cooling    = PILL_CANDLE_COOLING;
        ccfg.sparking   = PILL_CANDLE_SPARKING;
        ccfg.gust_gain  = PILL_CANDLE_GUST_GAIN;
        ccfg.gust_decay = PILL_CANDLE_GUST_DECAY;
        ccfg.flicker    = PILL_CANDLE_FLICKER;
        ccfg.blow_ms    = PILL_CANDLE_BLOW_MS;
        ccfg.relight_ms = PILL_CANDLE_RELIGHT_MS;
        ccfg.orient_lsb = PILL_CANDLE_ORIENT_LSB; /* 竖直换向死区（1.3.0）：死区外屏底/屏顶两态切换 */
        s_candle = candle_sim_create(&ccfg, 0xC0FFEE11u); /* 进蜡烛 = 出生即点燃（活动量满，热场自然起势） */
        if (s_candle == NULL)
        {
            PILL_LOG("[sim] candle create fail\r\n");
            return 1;
        }
    }
    else /* PILL_MODE_LIFE */
    {
        life_config_t    lcfg;
        const liquid_geometry_t *geom = pill_liquid_geometry();

        lcfg.mask         = geom->mask;
        lcfg.rows         = (uint8_t)geom->rows;
        lcfg.cols         = (uint8_t)geom->cols;
        lcfg.gen_ms       = PILL_LIFE_GEN_MS;
        lcfg.stable_gens  = PILL_LIFE_STABLE_GENS;
        lcfg.seed_density = PILL_LIFE_SEED_DENSITY;
        s_life = life_sim_create(&lcfg, 0xBEEFCAFEu); /* 进生命 = 播新种（create 即播种） */
        if (s_life == NULL)
        {
            PILL_LOG("[sim] life create fail\r\n");
            return 1;
        }
    }
    return 0;
}

/**
 * @brief      初始化帧缓冲与默认模式引擎（幂等：重复调用先销毁全部旧资源）
 * @param      无
 * @return     0 成功；1 失败（仅默认模式引擎创建失败——堆严重不足时才可能发生；
 *             具体引擎名已由 mode_enter PILL_LOG 报出）
 * @note 2026-10-17 内存整改（用户定稿）：不再六引擎常驻，只创建默认模式；
 * 其余模式在 pill_sim_toggle_mode 切入时创建、切出时销毁（单模式驻留，
 * 堆峰值 ~1.7KB）。原分引擎返回码 2..7 的诊断信息由 mode_enter 的 PILL_LOG 承接。
 */
uint8_t pill_sim_init(void)
{
    uint8_t i;

    s_ready = 0u;

    /* 幂等清理：退掉七模式各自可能持有的资源（正常只有当前模式非空） */
    mode_leave(PILL_MODE_LIQUID);
    mode_leave(PILL_MODE_SAND);
    mode_leave(PILL_MODE_SNAKE);
    mode_leave(PILL_MODE_DICE);
    mode_leave(PILL_MODE_TETRIS);
    mode_leave(PILL_MODE_LIFE);
    mode_leave(PILL_MODE_CANDLE);

    s_mode  = PILL_DEFAULT_MODE; /* pill_config.h：原版默认模式 */
    s_tilt  = 0u;
    for (i = 0u; i < PILL_LED_COUNT; i++)
    {
        s_cells[i] = 0u;
    }

    if (mode_enter(s_mode) != 0u)
    {
        return 1;
    }
    s_ready = 1u;
    return 0;
}

/**
 * @brief      查询当前模式
 * @param      无
 * @return     模式枚举（init 失败时返回默认液体模式）
 */
pill_mode_t pill_sim_mode(void)
{
    return s_mode;
}

/**
 * @brief      模式切换（重摇分发口，永远切模式；先销毁旧模式再创建新模式）
 * @param      无
 * @return     无
 * @note 沙→液→蜡烛→蛇→方块→骰子→生命→沙 七循环（2026-10-19 方块↔骰子互换定稿；
 * P11/P12 扩展，P13 插液↔蛇间）。
 * 2026-10-17 内存整改（用户定稿）：单模式驻留 —— mode_leave(prev) 销毁旧模式
 * 资源（沙含拓扑）→ mode_enter(next) 创建新模式，堆峰值 = 单模式最大占用
 * （沙 ~1.7KB）；先销毁后创建保证新引擎拿到刚释放的内存。创建失败仅
 * PILL_LOG 不停机：引擎 NULL 时 step 冻结上帧画面，可再摇走。
 * 进模式开新局语义由 create 天然满足：进蛇/进方块 = STANDBY 待机屏、
 * 进骰子 = 首帧新鲜熵选一面、进生命 = 播新种（无需 restart）。
 * 蛇死亡/分数/待机态的摇动拦截已删除（2026-10-16 手势分工整改）：死了也照样切走，
 * 不再卡死在蛇模式（方块/骰子同理，任何相位重摇一律切模式）。
 */
void pill_sim_toggle_mode(void)
{
    pill_mode_t prev = s_mode;
    pill_mode_t next;

    if (prev == PILL_MODE_SAND)
    {
        next = PILL_MODE_LIQUID;
    }
    else if (prev == PILL_MODE_LIQUID)
    {
        next = PILL_MODE_CANDLE;
    }
    else if (prev == PILL_MODE_CANDLE)
    {
        next = PILL_MODE_SNAKE;
    }
    else if (prev == PILL_MODE_SNAKE)
    {
        next = PILL_MODE_TETRIS;
    }
    else if (prev == PILL_MODE_TETRIS)
    {
        next = PILL_MODE_DICE;
    }
    else if (prev == PILL_MODE_DICE)
    {
        next = PILL_MODE_LIFE;
    }
    else
    {
        next = PILL_MODE_SAND;
    }

    mode_leave(prev);             /* 先释放旧模式资源 → 峰值 = 单模式占用 */
    s_mode = next;
    (void)mode_enter(next);       /* 失败已 PILL_LOG；step 冻结上帧，可再摇走 */
}

/**
 * @brief      直接切到指定模式（2026-10-19 新增：开机恢复关机存档模式）
 * @param[in]  mode 目标模式（PILL_MODE_COUNT 及以上判非法）
 * @return     0 成功（含目标 == 当前模式的空操作）；1 参数非法
 * @note 需在 pill_sim_init 之后调用；资源策略与 toggle 相同（mode_leave →
 * mode_enter 单模式驻留，先销毁后创建）。目标恰为当前模式时直接返回 ——
 * 开机 init 已按 PILL_DEFAULT_MODE 建局，存档恰为默认时省一次重建。
 * 创建失败仅 PILL_LOG 不停机（与 toggle 同语义）。
 */
uint8_t pill_sim_set_mode(pill_mode_t mode)
{
    if ((uint32_t)mode >= (uint32_t)PILL_MODE_COUNT)
    {
        return 1u;
    }
    if (mode == s_mode)
    {
        return 0u;
    }
    mode_leave(s_mode);
    s_mode = mode;
    (void)mode_enter(mode);       /* 失败已 PILL_LOG；step 冻结上帧 */
    return 0u;
}

/**
 * @brief      轻摇应用内操作分发（轻摇分发口）
 * @param      无
 * @return     无
 * @note 蛇：STANDBY/DEAD/SCORE/IDLE → start 重开直达 READY（READY/RUNNING 忽略防误触）；
 * 骰子：roll 掷骰（翻面序列，翻面中重摇 = 重掷）；
 * 方块：STANDBY/SCORE/IDLE → start 重开直达 READY（READY/RUNNING/FLASH 忽略防误触）；
 *       旋转已改走上倾操纵（2026-10-17 三轮定稿），轻摇只管开局/重开；
 * 生命：restart 手动播新种；蜡烛：candle_sim_app 吹熄↔复燃（吹熄中再摇 = 抢救复燃）；
 * 沙/液：无应用内操作
 */
void pill_sim_app_action(void)
{
    if (s_mode == PILL_MODE_SNAKE)
    {
        if (s_snake != NULL)
        {
            snake_info_t info;

            snake_sim_info(s_snake, &info);
            if ((info.state == SNAKE_STATE_STANDBY) ||
                (info.state == SNAKE_STATE_DEAD) ||
                (info.state == SNAKE_STATE_SCORE) ||
                (info.state == SNAKE_STATE_IDLE))
            {
                snake_sim_start(s_snake); /* 轻摇开局/重开：直达 READY 预热 */
            }
        }
    }
    else if (s_mode == PILL_MODE_DICE)
    {
        if (s_dice != NULL)
        {
            dice_sim_roll(s_dice);       /* 轻摇 = 掷骰（约 roll_ms 翻面后定格） */
        }
    }
    else if (s_mode == PILL_MODE_TETRIS)
    {
        if (s_tetris != NULL)
        {
            tetris_info_t info;

            tetris_sim_info(s_tetris, &info);
            if ((info.state == TETRIS_STATE_STANDBY) ||
                (info.state == TETRIS_STATE_SCORE) ||
                (info.state == TETRIS_STATE_IDLE))
            {
                tetris_sim_start(s_tetris); /* 轻摇开局/重开：直达 READY 预热 */
            }
        }
    }
    else if (s_mode == PILL_MODE_LIFE)
    {
        if (s_life != NULL)
        {
            life_sim_restart(s_life);    /* 轻摇 = 手动播新种 */
        }
    }
    else if (s_mode == PILL_MODE_CANDLE)
    {
        if (s_candle != NULL)
        {
            candle_sim_app(s_candle);    /* 轻摇 = 吹熄 ↔ 复燃 状态翻转 */
        }
    }
    /* 沙/液：无应用内操作 */
}

/**
 * @brief        推进一帧模拟并刷新内部帧缓冲
 * @param[in]    g 本帧重力观测（非 NULL）
 * @param[in]    now_ms 当前毫秒时刻（时间注入，蛇引擎据此驱动内部状态机）
 * @return       0 成功；1 未初始化或参数非法
 */
uint8_t pill_sim_step(const pill_gravity_t *g, uint32_t now_ms)
{
    if ((g == NULL) || (s_ready == 0u))
    {
        return 1;
    }

    /* tilt 恒按本帧观测更新（沙节拍与模式无关，供 next_period 使用） */
    {
        int32_t ax = (g->sx < 0) ? -(int32_t)g->sx : (int32_t)g->sx;
        int32_t ay = (g->sy < 0) ? -(int32_t)g->sy : (int32_t)g->sy;
        s_tilt = (uint32_t)(ax + ay);
    }

    if (s_mode == PILL_MODE_LIQUID)
    {
        const liquid_geometry_t *geom = pill_liquid_geometry();
        const liquid_params_t *p = liquid_params_default();
        uint16_t i;
        uint16_t n = 0u;

        if (s_liquid == NULL) /* 创建失败降级：冻结上帧画面 */
        {
            return 1;
        }
        /* 死区已在 pill_gravity 完成；此处只做 gravity_scale(1.4) 缩放 */
        liquid_sim_step(s_liquid, g->gx * p->gravity_scale, g->gy * p->gravity_scale);
        liquid_sim_get_density(s_liquid, s_density);

        /* density → cells：mask 行主序压成 96 字节，越界/钳位与原版 draw 一致 */
        for (i = 0u; i < (uint16_t)(geom->rows * geom->cols); i++)
        {
            if (geom->mask[i] == 0u)
            {
                continue;
            }
            if (n >= PILL_LED_COUNT)
            {
                break;
            }
            {
                float d = s_density[i];
                if (d < 0.0f)
                {
                    d = 0.0f;
                }
                else if (d > 255.0f)
                {
                    d = 255.0f;
                }
                s_cells[n] = (uint8_t)(d * PILL_BRIGHTNESS_MAX / 255.0f + 0.5f);
            }
            n++;
        }
    }
    else if (s_mode == PILL_MODE_SAND)
    {
        const uint8_t *sc;
        uint16_t i;

        if ((s_sand == NULL) || (s_topo == NULL)) /* 创建失败降级：冻结上帧画面 */
        {
            return 1;
        }
        sc = sand_sim_cells(s_sand);
        /* g_row = 向下 = gy 分量，g_col = 向右 = gx 分量（BMA530 等效 LSB） */
        sand_sim_step(s_sand, g->sy, g->sx);
        for (i = 0u; i < PILL_LED_COUNT; i++)
        {
            s_cells[i] = (sc[i] != 0u) ? PILL_BRIGHTNESS_MAX : 0u; /* 占用即全亮，速度不影响亮度 */
        }
    }
    else if (s_mode == PILL_MODE_SNAKE)
    {
        const uint8_t *sc;
        uint16_t i;

        /* 蛇：sx/sy LSB 直喂状态机（含平放暂停/死区/迟滞全在 L1 内），now_ms 驱动 tick */
        if (s_snake == NULL)
        {
            return 1;
        }
        snake_sim_step(s_snake, g->sx, g->sy, now_ms);
        sc = snake_sim_cells(s_snake);
        if (sc != NULL)
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                s_cells[i] = sc[i]; /* snake_sim 已按同一压缩序输出 0/63 */
            }
        }
    }
    else if (s_mode == PILL_MODE_DICE)
    {
        const uint8_t *sc;
        uint16_t i;

        /* 骰子：不消费重力（掷骰由轻摇触发），now_ms 驱动翻面/定格 */
        if (s_dice == NULL)
        {
            return 1;
        }
        dice_sim_step(s_dice, now_ms);
        sc = dice_sim_cells(s_dice);
        if (sc != NULL)
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                s_cells[i] = sc[i]; /* dice_sim 已按同一压缩序输出 0/63 */
            }
        }
    }
    else if (s_mode == PILL_MODE_TETRIS)
    {
        const uint8_t *sc;
        uint16_t i;

        /* 方块：sx/sy LSB 喂操纵（死区/换轴迟滞在 L1 内），now_ms 驱动重力/阶段计时 */
        if (s_tetris == NULL)
        {
            return 1;
        }
        tetris_sim_step(s_tetris, g->sx, g->sy, now_ms);
        sc = tetris_sim_cells(s_tetris);
        if (sc != NULL)
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                s_cells[i] = sc[i]; /* tetris_sim 已按同一压缩序输出 0..63 */
            }
        }
    }
    else if (s_mode == PILL_MODE_CANDLE)
    {
        const uint8_t *sc;
        uint16_t i;

        /* 蜡烛：gx/gy 仅喂阵风（Fire2012 热场，方向固定屏底根部），
         * now_ms 驱动内部热传播 tick（tick_ms 自计时） */
        if (s_candle == NULL)
        {
            return 1;
        }
        candle_sim_step(s_candle, g->gx, g->gy, now_ms);
        sc = candle_sim_cells(s_candle);
        if (sc != NULL)
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                s_cells[i] = sc[i]; /* candle_sim 已量化为 0..63 显示等级 */
            }
        }
    }
    else
    {
        const uint8_t *sc;
        uint16_t i;

        /* 生命：不消费重力（全自动演化），now_ms 驱动代推进 */
        if (s_life == NULL)
        {
            return 1;
        }
        life_sim_step(s_life, now_ms);
        sc = life_sim_cells(s_life);
        if (sc != NULL)
        {
            for (i = 0u; i < PILL_LED_COUNT; i++)
            {
                s_cells[i] = sc[i]; /* life_sim 已按同一压缩序输出 0/63 */
            }
        }
    }
    return 0;
}

/**
 * @brief        下一帧节拍（供 pill_app 调度）
 * @param        无
 * @return       液体 0（尽力而为）；沙 = PILL_SAND_DELAY_MS(|sx|+|sy|) 夹取 [20,200]；
 *               蛇/骰子/方块/生命/蜡烛 = 各自 FRAME_MS（20ms 输入采样帧，
 *               保证摇动检测分辨率；蛇 tick/方块重力/生命代/蜡烛热传播在 L1 内自计时）
 */
uint32_t pill_sim_next_period_ms(void)
{
    if (s_mode == PILL_MODE_LIQUID)
    {
        return PILL_LIQUID_FRAME_MS; /* 0 = 尽力而为（原版无延时） */
    }
    if (s_mode == PILL_MODE_SNAKE)
    {
        return PILL_SNAKE_FRAME_MS; /* 蛇：20ms 采样帧，内部 400ms tick 自计时 */
    }
    if (s_mode == PILL_MODE_DICE)
    {
        return PILL_DICE_FRAME_MS;  /* 骰子：20ms 采样帧，翻面/定格在 L1 内自计时 */
    }
    if (s_mode == PILL_MODE_TETRIS)
    {
        return PILL_TETRIS_FRAME_MS; /* 方块：20ms 采样帧，重力/阶段计时在 L1 内自计时 */
    }
    if (s_mode == PILL_MODE_LIFE)
    {
        return PILL_LIFE_FRAME_MS;  /* 生命：20ms 采样帧，内部按 PILL_LIFE_GEN_MS 判代 */
    }
    if (s_mode == PILL_MODE_CANDLE)
    {
        return PILL_CANDLE_FRAME_MS; /* 蜡烛：20ms 采样帧，热传播按 PILL_CANDLE_TICK_MS 自计时 */
    }
    return PILL_SAND_DELAY_MS(s_tilt);
}


/**
 * @brief        取内部帧缓冲（cells 总线）
 * @param        无
 * @return       96 字节缓冲指针（init 失败时为 NULL）
 */
const uint8_t *pill_sim_cells(void)
{
    return (s_ready != 0u) ? s_cells : (const uint8_t *)NULL;
}

/**
 * @brief        查询当前模式是否分级画面（亮度双通道分流依据）
 * @param        无
 * @return       1 分级（液体/蜡烛）；0 二值非亮即灭（沙/蛇/骰子/方块/生命/数字）
 */
uint8_t pill_sim_mode_is_graded(void)
{
    return ((s_mode == PILL_MODE_LIQUID) || (s_mode == PILL_MODE_CANDLE)) ? 1u : 0u;
}
