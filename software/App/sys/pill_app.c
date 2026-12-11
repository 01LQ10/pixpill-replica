/**
 * @file      pill_app.c
 * @brief     应用入口源文件（模块装配 + 帧循环）
 * @version   1.7.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>架构骨架，函数体为占位
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P3 落地：模块装配 + HAL 节拍帧循环（main 接入待用户确认）
 * <tr><td>2026/10/15  <td>1.2.0    <td>PixPill  <td>main 已接入；power 装配随 PILL_POWER_EN 编译门控；新增 PILL_SIM_DEBUG ASCII 地图观察通道（无屏阶段）
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>移除帧循环遗留的每帧 charg:[%u] 调试打印（PA6 充电状态，已获批删除）
 * <tr><td>2026/10/17  <td>1.4.0    <td>PixPill  <td>新增 IWDG 看门狗（PILL_WDT_*）：入口启动、帧循环喂狗，防卡死跑飞（用户第 4 项需求）
 * <tr><td>2026/10/18  <td>1.5.0    <td>PixPill  <td>重力样本失效边界/SC7A20H 自动恢复与 ER1；非液体模式 SysTick+WFI 帧间浅睡眠
 * <tr><td>2026/10/18  <td>1.6.0    <td>PixPill  <td>守卫区分 1=真读失败 / 2=无新样本（液体快速帧 ODR 等待不误判、
 *                                                    不触发 deinit 抖动；数据冻死仍由陈旧判定兜底）
 * <tr><td>2026/10/19  <td>1.7.0    <td>PixPill  <td>开机恢复上次关机模式：pill_sim_init 后 pill_persist_load_mode，
 *                                                    有效则 pill_sim_set_mode 切到存档模式（无存档保持默认）
 * </table>
 */

/*
 * pill_app.c — L4/L5 应用入口（唯一 while(1)，ADR-A3）
 *
 * 装配顺序（架构设计 §3.9）：
 *   init: render → power（仅 PILL_POWER_EN=1）→ sim → fsm → gravity guard
 *   loop: gravity guard 读样本/按阈值重初始化 → fsm_step(&g, valid, error, now)
 *         返回 period → period>0 时在 SysTick WFI 浅睡眠，period=0（液体尽力而为）
 *         立即进入下一帧。
 * 观察通道（PILL_SIM_DEBUG，LED 屏未到货阶段）：每 PILL_SIM_DEBUG_MS 把 96 格
 * cells 按掩码重建为 18×6 ASCII 地图打印（'#=亮 .=灭'，掩码外留空保持胶囊轮廓），
 * 附状态行（fsm 状态 + 本帧 sx/sy），串口即可核对模拟是否在跑、沙粒是否随倾角移动。
 * 本文件是 App 层唯一允许调用 HAL（HAL_GetTick/__WFI）的模块；
 * I2C/SPI 外设由各自 interface 层按需自初始化，main 只需先 init UART。
 * 看门狗（PILL_WDT_EN=1，2026-10-17；重装值 2026-10-18 提至 400）：pill_app_run
 * 入口即启动 IWDG（典型约 2.7s 超时，须覆盖 ship 阻塞序列 1.1s），
 * 帧循环每帧喂狗；任一 init 失败的停机循环不喂 → 芯片复位重启重试（自愈瞬态故障，
 * 持续故障则周期性打日志）。断点调试会因 halt 超时复位，调试时临时 PILL_WDT_EN=0。
 * 显示/模拟/电源初始化失败仍串口打印并停机；加速度计初始化失败改为
 * 有界重试并在持续故障时显示 ER1，避免传感器故障导致设备启动锁死。
 */
#include "pill_app.h"
#include "pill_gravity.h"
#include "pill_render.h"
#include "pill_power.h"
#include "pill_persist.h" /* 开机恢复上次关机模式 */
#include "pill_sim.h"
#include "pill_shake.h"
#include "pill_fsm.h"
#include "pill_config.h"   /* PILL_RENDER_*_EN / PILL_POWER_EN / PILL_SIM_DEBUG 启动横幅与门控用 */
#include "pill_geometry.h" /* pill_liquid_geometry：ASCII 地图按掩码重建用（L1，App 可依赖） */
#include "pill_brightness.h"
#include "main.h"          /* HAL_GetTick / __WFI */
#include <stdio.h>

#define PILL_GRAVITY_NEUTRAL ((pill_gravity_t){0.0f, 0.0f, 0, 0})

typedef struct
{
    uint32_t last_good_ms;
    uint32_t next_init_ms;
    uint8_t initialized;
    uint8_t sample_valid;
    uint8_t error_active;
    uint8_t read_failures;
    uint8_t init_failures;
    uint8_t recovery_reads;
} pill_app_gravity_guard_t;

static pill_app_gravity_guard_t s_gravity_guard;

static uint8_t pill_app_time_reached(uint32_t now, uint32_t deadline)
{
    return ((int32_t)(now - deadline) >= 0) ? 1u : 0u;
}

static void pill_app_gravity_guard_start(uint32_t now_ms)
{
    s_gravity_guard.last_good_ms = now_ms;
    s_gravity_guard.next_init_ms = now_ms;
    s_gravity_guard.initialized = 0u;
    s_gravity_guard.sample_valid = 0u;
    s_gravity_guard.error_active = 0u;
    s_gravity_guard.read_failures = 0u;
    s_gravity_guard.init_failures = 0u;
    s_gravity_guard.recovery_reads = 0u;

    if (pill_gravity_init() == 0u)
    {
        s_gravity_guard.initialized = 1u;
        PILL_LOG("[grav] init ok\r\n");
    }
    else
    {
        s_gravity_guard.init_failures = 1u;
        s_gravity_guard.next_init_ms = now_ms + PILL_GRAVITY_INIT_RETRY_MS;
        PILL_LOG("[grav] init failed (1/%u), retry scheduled\r\n",
                 (unsigned)PILL_GRAVITY_INIT_FAIL_LIMIT);
    }
}

static void pill_app_gravity_guard_update(pill_gravity_t *g, uint32_t now_ms)
{
    if (s_gravity_guard.initialized != 0u)
    {
        uint8_t gret = pill_gravity_update(g);

        if (gret == 0u)
        {
            now_ms = HAL_GetTick();
            s_gravity_guard.last_good_ms = now_ms;
            s_gravity_guard.read_failures = 0u;

            if (s_gravity_guard.error_active != 0u)
            {
                if (s_gravity_guard.recovery_reads < PILL_GRAVITY_RECOVER_READS)
                {
                    s_gravity_guard.recovery_reads++;
                }
                if (s_gravity_guard.recovery_reads >= PILL_GRAVITY_RECOVER_READS)
                {
                    s_gravity_guard.error_active = 0u;
                    s_gravity_guard.sample_valid = 1u;
                    s_gravity_guard.init_failures = 0u;
                    s_gravity_guard.recovery_reads = 0u;
                    PILL_LOG("[grav] recovered\r\n");
                }
                else
                {
                    s_gravity_guard.sample_valid = 0u;
                }
            }
            else
            {
                s_gravity_guard.sample_valid = 1u;
            }
        }
        else if (gret == 1u)
        {
            now_ms = HAL_GetTick();
            if (s_gravity_guard.read_failures < PILL_GRAVITY_READ_FAIL_LIMIT)
            {
                s_gravity_guard.read_failures++;
            }
            s_gravity_guard.recovery_reads = 0u;

            if ((s_gravity_guard.read_failures >= PILL_GRAVITY_READ_FAIL_LIMIT) ||
                ((uint32_t)(now_ms - s_gravity_guard.last_good_ms) >= PILL_GRAVITY_STALE_MS))
            {
                s_gravity_guard.initialized = 0u;
                s_gravity_guard.sample_valid = 0u;
                s_gravity_guard.next_init_ms = now_ms + PILL_GRAVITY_INIT_RETRY_MS;
                PILL_LOG("[grav] read failed (%u), sample invalid; recovery scheduled\r\n",
                         (unsigned)s_gravity_guard.read_failures);
            }
        }
        /* gret == 2：无新样本（总线健康，ODR 周期未到）——不计失败、不刷新
         * last_good；数据引擎若冻死（ZYXDA 恒 0），由下方陈旧判定 500ms 兜底
         * 转 ER1 并触发重初始化（2026-10-18：液体模式 <10ms 快速帧时
         * ODR 等待属正常现象，不得累计成故障） */
    }

    /* 陈旧兜底：初始化在位但 500ms 无有效样本（含“init 成功但数据永不出”
     * 的冻结场景）→ 释放并排期重初始化。须含 initialized!=0 门控：
     * 若无门控，initialized==0 等待期间会每帧把 next_init 不断后推，重试饿死 */
    if ((s_gravity_guard.initialized != 0u) &&
        ((uint32_t)(now_ms - s_gravity_guard.last_good_ms) >= PILL_GRAVITY_STALE_MS))
    {
        s_gravity_guard.initialized = 0u;
        s_gravity_guard.sample_valid = 0u;
        s_gravity_guard.next_init_ms = now_ms + PILL_GRAVITY_INIT_RETRY_MS;
        s_gravity_guard.recovery_reads = 0u;
        PILL_LOG("[grav] sample stale; recovery scheduled\r\n");
    }

    if ((uint32_t)(now_ms - s_gravity_guard.last_good_ms) >= PILL_GRAVITY_STALE_MS)
    {
        if (s_gravity_guard.error_active == 0u)
        {
            s_gravity_guard.error_active = 1u;
            PILL_LOG("[grav] unavailable -> ER1\r\n");
        }
    }

    if ((s_gravity_guard.initialized == 0u) &&
        (pill_app_time_reached(now_ms, s_gravity_guard.next_init_ms) != 0u))
    {
        if (pill_gravity_init() == 0u)
        {
            s_gravity_guard.initialized = 1u;
            s_gravity_guard.read_failures = 0u;
            s_gravity_guard.init_failures = 0u;
            s_gravity_guard.next_init_ms = now_ms;
            /* 重置陈旧基线：给首样本一个完整 STALE 窗口。否则液体模式快速帧
             * （帧距 < ODR 10ms）下，init 后首个读样必为“无新样本”，陈旧判定
             * 立刻用重启前的 last_good 触发 → 反复 deinit/init 活锁，永远等不到
             * 数据就绪（2026-10-18 修复） */
            s_gravity_guard.last_good_ms = now_ms;
            PILL_LOG("[grav] reinit ok; validating samples\r\n");
        }
        else
        {
            now_ms = HAL_GetTick();
            if (s_gravity_guard.init_failures < PILL_GRAVITY_INIT_FAIL_LIMIT)
            {
                s_gravity_guard.init_failures++;
            }
            if (s_gravity_guard.init_failures >= PILL_GRAVITY_INIT_FAIL_LIMIT)
            {
                if (s_gravity_guard.error_active == 0u)
                {
                    PILL_LOG("[grav] init failed (%u consecutive) -> ER1\r\n",
                             (unsigned)s_gravity_guard.init_failures);
                }
                s_gravity_guard.error_active = 1u;
                s_gravity_guard.next_init_ms = now_ms + PILL_GRAVITY_ERROR_RETRY_MS;
            }
            else
            {
                s_gravity_guard.next_init_ms = now_ms + PILL_GRAVITY_INIT_RETRY_MS;
                PILL_LOG("[grav] init failed (%u/%u)\r\n",
                         (unsigned)s_gravity_guard.init_failures,
                         (unsigned)PILL_GRAVITY_INIT_FAIL_LIMIT);
            }
        }
    }

    if (s_gravity_guard.sample_valid == 0u)
    {
        *g = PILL_GRAVITY_NEUTRAL;
    }
}

static void pill_app_wait_with_wfi(uint32_t period_ms)
{
    uint32_t start_ms = HAL_GetTick();

    while ((uint32_t)(HAL_GetTick() - start_ms) < period_ms)
    {
        __WFI();
    }
}

#if PILL_SIM_DEBUG && PILL_DEBUG_LOG
/**
 * @brief      ASCII 模拟地图打印（PILL_SIM_DEBUG 观察通道，随 PILL_DEBUG_LOG 一起剔除）
 * @param[in]  g 本帧重力观测
 * @param[in]  now 当前时刻
 * @return     无
 * @note cells 为“行主序过掩码”压缩的 LED 索引序（ADR-A2），重建地图须同步走掩码；
 *       亮度 ≥32 记 '#'（沙模式恒全亮，液体密度用此阈值粗看分布）。
 */
static void pill_app_dump(const pill_gravity_t *g, uint32_t now)
{
    const liquid_geometry_t *geom = pill_liquid_geometry();
    const uint8_t *cells = pill_sim_cells();
    uint16_t n = 0u;
    uint8_t r;
    uint8_t c;

    if ((geom == NULL) || (cells == NULL))
    {
        return;
    }
    PILL_LOG("[sim] t=%lu state=%d sx=%d sy=%d\r\n",
             (unsigned long)now, (int)pill_fsm_state(),
             (int)g->sx, (int)g->sy);
    for (r = 0u; r < geom->rows; r++)
    {
        for (c = 0u; c < geom->cols; c++)
        {
            if (geom->mask[(uint16_t)r * geom->cols + c] == 0u)
            {
                PILL_LOG(" "); /* 掩码外：保持胶囊轮廓占位 */
            }
            else
            {
                PILL_LOG("%c", (cells[n] >= (PILL_BRIGHTNESS_LEVELS / 2u)) ? '#' : '.');
                n++;
            }
        }
        PILL_LOG("\r\n");
    }
}
#endif /* PILL_SIM_DEBUG && PILL_DEBUG_LOG */

#if PILL_WDT_EN
/**
 * @brief      IWDG 独立看门狗句柄（PILL_WDT_EN=0 时整段不编译）
 */
static IWDG_HandleTypeDef s_hwdg;

/**
 * @brief      启动独立看门狗（超时 ≈ PILL_WDT_RELOAD×256/LSI，约 2.7s@37.5kHz）
 * @param      无
 * @return     无（启动失败仅继续运行 —— 看门狗是兜底，不阻塞主流程）
 */
static void pill_app_wdt_start(void)
{
    s_hwdg.Instance       = IWDG;
    s_hwdg.Init.Prescaler = IWDG_PRESCALER_256;
    s_hwdg.Init.Reload    = PILL_WDT_RELOAD;
    (void)HAL_IWDG_Init(&s_hwdg);
}

/**
 * @brief      喂狗（帧循环每帧调用）
 * @param      无
 * @return     无
 */
static void pill_app_wdt_feed(void)
{
    (void)HAL_IWDG_Refresh(&s_hwdg);
}
#else
#define pill_app_wdt_start() ((void)0)
#define pill_app_wdt_feed()  ((void)0)
#endif /* PILL_WDT_EN */

/**
 * @brief      应用主流程：装配全部模块并进入帧循环
 * @param      无
 * @return     无（不返回；init 失败则打印后停机）
 */
void pill_app_run(void)
{
    pill_gravity_t last_g;
    uint8_t ret;
#if PILL_SIM_DEBUG && PILL_DEBUG_LOG
    uint32_t next_dump = 0u; /* 0 → 首帧立即打印，作为“循环活着”的信号 */
#endif

    last_g = PILL_GRAVITY_NEUTRAL;

    pill_app_wdt_start(); /* 先起狗：此后任何 init 停机循环/跑飞都由 ~2.7s 复位兜底 */

    if (pill_render_init() != 0u)
    {
        PILL_LOG("[app] init FAIL: render\r\n");
        for (;;)
        {
        }
    }
#if PILL_POWER_EN
    if (pill_power_init() != 0u)
    {
        PILL_LOG("[app] init FAIL: power (nPM1100)\r\n");
        for (;;)
        {
        }
    }
#endif
    if ((ret = pill_sim_init()) != 0u)
    {
        PILL_LOG("[app] init FAIL: sim (ret=%u)\r\n", ret);
        for (;;)
        {
        }
    }
    { /* 开机恢复上次关机保存的模式（2026-10-19）：无存档/损坏 → 保持 init 默认 */
        const pill_mode_t saved = pill_persist_load_mode();
        if (saved != PILL_MODE_COUNT)
        {
            (void)pill_sim_set_mode(saved);
            PILL_LOG("[app] restore mode=%d (last shutdown)\r\n", (int)saved);
        }
    }
    if (pill_fsm_init() != 0u)
    {
        PILL_LOG("[app] init FAIL: fsm\r\n");
        for (;;)
        {
        }
    }
    pill_app_gravity_guard_start(HAL_GetTick());
    PILL_LOG("[app] pill_app run (mode=%d hw=%d pwr=%d)\r\n",
             (int)pill_sim_mode(), (int)PILL_RENDER_HW_EN, (int)PILL_POWER_EN);

    /* ---- 帧循环（唯一 while(1)） ---- */
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        uint32_t period;
        pill_fsm_error_t app_error;

        pill_app_wdt_feed(); /* 每帧喂狗；循环卡死 → IWDG 复位重启 */
        pill_app_gravity_guard_update(&last_g, now);
        now = HAL_GetTick(); /* I2C 事务可能耗时，以当前 tick 驱动 FSM */
        app_error = (s_gravity_guard.error_active != 0u)
                        ? PILL_FSM_ERROR_GRAVITY
                        : PILL_FSM_ERROR_NONE;
        period = pill_fsm_step(&last_g, s_gravity_guard.sample_valid,
                               app_error, now);

#if PILL_SIM_DEBUG && PILL_DEBUG_LOG
        if ((int32_t)(now - next_dump) >= 0)
        {
            pill_app_dump(&last_g, now);
            next_dump = now + PILL_SIM_DEBUG_MS;
        }
#endif
        if (period > 0u)
        {
            pill_app_wait_with_wfi(period);
        }
        /* period = 0 → 尽力而为，立即下一帧（原版液体模式语义） */
    }
}
