/**
 * @file      pill_fsm.c
 * @brief     应用状态机源文件（BOOT/RUNNING/SHUTDOWN，唯一编排器）
 * @version   1.9.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P4~P6 落地：三状态 + 充电/ERR 时间覆盖层 + 事件优先级编排
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>SHUTDOWN 增补船运失败分支：ERR 警示 PILL_SHIP_FAIL_ERR_MS 后回 RUNNING 下轮重试
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>修复充电中反复进船运/开机循环：船运前复查充电则中止回 RUNNING；失败警示/中止/FAULT 清除均重置静止基线
 * <tr><td>2026/10/16  <td>1.4.0    <td>PixPill  <td>手势分工整改：轻摇（半程）达标 → pill_sim_app_action 应用内操作；重摇（全程序）照旧切模式
 * <tr><td>2026/10/18  <td>1.5.0    <td>PixPill  <td>传感器样本失效时冻结静止/手势；统一 ER1/ER2/ER3 覆盖显示，船运失败显示 ER3
 * <tr><td>2026/10/18  <td>1.6.0    <td>PixPill  <td>init 复位船运失败警示标志（消除静态量残留的防御性缺口）
 * <tr><td>2026/10/19  <td>1.7.0    <td>PixPill  <td>亮度双通道分流：二值画面（ERR/开机/关机/船运失败动画 + 非分级模式帧）
 *                                                   改走 pill_render_push_binary（PILL_ON_PWM）；充电动画呼吸与分级模式帧照旧 gamma
 * <tr><td>2026/10/19  <td>1.8.0    <td>PixPill  <td>充电边沿检测改走 pill_power_charging_filtered（100ms×16 位滤波）：
 *                                                   快充满 CHG 抖动不再反复触发充电动画/静止门控；ERR/船运预检仍走原始电平
 * <tr><td>2026/10/19  <td>1.9.0    <td>PixPill  <td>进 SHUTDOWN（静止到期）时 pill_persist_save_mode 保存当前模式，
 *                                                   供下次开机恢复（关机动画 600ms 后才船运，保存先于掉电完成）
 * </table>
 */

/*
 * pill_fsm.c — L4 应用编排（唯一编排器，ADR-A3）
 *
 * step 内部顺序是架构约束（见 pill_fsm.h 头注释），与原版 cpp_main
 * “状态切换仅在主循环入口判断”的语义逐项对齐：
 *   ① 事件采样，优先级 ERR > 充电插入 > 静止到期 > 手势；
 *   ② 状态转移（唯一转移点）：
 *      BOOT ─动画完成→ RUNNING
 *      RUNNING ─故障→ 覆盖层（暂停模拟闪 ERn，清除后恢复；FAULT 期间冻结
 *               静止计时与充电边沿 —— 与原版 ERR 阻塞循环等效，清除时重置基线）
 *      RUNNING ─充电插入→ 覆盖层（充电动画 4s 后返回模拟，充电继续；充电在位
 *               时静止计时冻结，不进 SHUTDOWN —— nPM1100 船运需 VBUS 断开）
 *      RUNNING ─静止 22s（未充电）→ SHUTDOWN（进入时存档当前模式并起关机动画）
 *      SHUTDOWN ─关机动画完且未充电→ pill_render_sleep + pill_power_ship() 进船运（不返回）；
 *               期间插入充电 → 中止关机回 RUNNING；船运未生效 → ERR 警示
 *               PILL_SHIP_FAIL_ERR_MS → 重置静止基线回 RUNNING（下轮重试）
 *   ③ 状态体渲染：BOOT→anim；RUNNING→pill_sim_step（或覆盖层 anim）；
 *      SHUTDOWN→anim；全部经 pill_render_push / pill_render_push_binary 上屏
 *      （亮度双通道 2026-10-19：二值画面走 PILL_ON_PWM，分级走 gamma）；
 *   ④ 返回下一帧周期（供 pill_app 节拍）：动画态 16ms 心跳、模拟态按引擎节拍。
 * 依赖：L2（gravity/render/power）+ L3（sim/shake/anim）。
 * fsm 不读硬件寄存器、不调 HAL_GetTick（时间经参数注入，R3 思路）。
 */
#include "pill_fsm.h"
#include "pill_config.h"
#include "pill_sim.h"
#include "pill_shake.h"
#include "pill_anim.h"
#include "pill_render.h"
#include "pill_power.h"
#include "pill_persist.h" /* 关机存档当前模式（进 SHUTDOWN 时保存） */
#include <stddef.h> /* NULL */

#define PILL_FSM_TICK_MS 16u /**< 动画/覆盖层心跳（原版 HAL_Delay(16)） */

static pill_state_t s_state = PILL_STATE_BOOT; /**< 当前状态（规则 R5：状态私有） */

/* ---- RUNNING 内的时间覆盖层状态（不构成独立状态，A7 决策） ---- */
static uint8_t  s_err_active;      /**< ERR 覆盖层激活（FAULT 电平驱动） */
static uint8_t  s_err_code;        /**< 当前覆盖层 ERn 编号 */
static uint8_t  s_charge_active;   /**< 充电插入沿 → 起充电动画 */
static uint8_t  s_charge_done;     /**< 充电动画 4s 已播完 → 恢复模拟 */
static uint8_t  s_was_charging;    /**< 上一帧充电电平（边沿检测） */
static uint32_t s_charge_start_ms; /**< 充电动画起始时刻 */
static uint8_t  s_ship_fail_phase;    /**< SHUTDOWN 内：1=船运失败 ERR 警示阶段 */
static uint32_t s_ship_fail_start_ms; /**< ERR 警示起始时刻 */

/**
 * @brief      RUNNING 状态体：事件采样（含覆盖层）→ 转移 → 渲染 → 返回节拍
 * @param[in]  g 本帧重力观测
 * @param[in]  now_ms 当前时刻
 * @return     下一帧周期（ms）
 */
static uint32_t pill_fsm_running(const pill_gravity_t *g, uint8_t gravity_valid,
                                 pill_fsm_error_t app_error, uint32_t now_ms)
{
    pill_power_state_t pwr = pill_power_state();
    pill_fsm_error_t error_code = app_error;
    uint8_t cells[PILL_LED_COUNT];
    static uint8_t s_pwr_prev = 0xFFu; /* 上次记录的电源状态（首帧必不等 → 首帧也打点） */

    /* ①-0 电源状态变化打点（P7 验证观察通道：插拔 USB / ERR 进出即时可见） */
    if (pwr != (pill_power_state_t)s_pwr_prev)
    {
        PILL_LOG("[pwr] state=%u (0=ok 1=chg 2=fault)\r\n", (unsigned)pwr);
        s_pwr_prev = (uint8_t)pwr;
    }

    /* 电源故障优先于传感器故障；显示恢复期间仍由 app 层继续尝试传感器重连 */
    if (pwr == PILL_PWR_FAULT)
    {
        error_code = PILL_FSM_ERROR_POWER;
    }

    /* ①-1 故障覆盖层：显示 ERn；同一错误持续时不重置闪烁节拍 */
    if (error_code != PILL_FSM_ERROR_NONE)
    {
        if ((s_err_active == 0u) || (s_err_code != (uint8_t)error_code))
        {
            s_err_active = 1u;
            s_err_code = (uint8_t)error_code;
            (void)pill_anim_start_error(s_err_code);
        }
        (void)pill_anim_update(now_ms, cells);
        (void)pill_render_push_binary(cells); /* ERR 字形二值：PILL_ON_PWM 通道 */
        return PILL_FSM_TICK_MS;
    }
    if (s_err_active != 0u)
    {
        s_err_active = 0u;
        s_err_code = (uint8_t)PILL_FSM_ERROR_NONE;
        pill_anim_stop(); /* 清除后下一帧即 push 模拟帧，恢复画面 */
        pill_power_still_reset(now_ms); /* FAULT 期间静止语义=冻结：清除后重新
                                        * 累计完整窗口（原实现把故障时长计入
                                        * 静止，清除后可能立即转 SHUTDOWN） */
    }

    if (pwr != PILL_PWR_FAULT)
    {
        /* 充电电平走滤波（2026-10-19）：快充满时 CHG 周期性抖动不再反复
         * 触发充电动画/停播边沿；pwr（原始电平）仍用于 FAULT 即时响应与日志 */
        uint8_t charging = pill_power_charging_filtered(now_ms);

        /* ①-2 充电边沿：插入 → 起 4s 充电动画覆盖层；拔出 → 停覆盖层 */
        if ((charging != 0u) && (s_was_charging == 0u))
        {
            s_charge_active   = 1u;
            s_charge_done     = 0u;
            s_charge_start_ms = now_ms;
            (void)pill_anim_start(PILL_ANIM_CHARGE);
        }
        if ((charging == 0u) && (s_was_charging != 0u))
        {
            if (s_charge_active != 0u)
            {
                pill_anim_stop();
            }
            s_charge_active = 0u;
            s_charge_done   = 0u;
        }
        if ((s_charge_active != 0u) && (s_charge_done == 0u) &&
            ((uint32_t)(now_ms - s_charge_start_ms) >= PILL_CHARGE_ANIM_MS))
        {
            pill_anim_stop();  /* 4s 到 → 回到模拟（充电继续，不再遮挡） */
            s_charge_done = 1u;
        }
        s_was_charging = charging;

        if (gravity_valid != 0u)
        {
            /* ①-3 静止计时：22s 到期 → 转 SHUTDOWN（进入即存档当前模式 + 起关机动画） */
            pill_power_still_update(g, now_ms);
            if (pill_power_still_expired() != 0u)
            {
                PILL_LOG("[pwr] still %ums -> SHUTDOWN\r\n", (unsigned)PILL_STILL_MS);
                (void)pill_persist_save_mode(pill_sim_mode()); /* 关机前存档：其后 600ms 动画才船运，掉电前必已完成 */
                s_state = PILL_STATE_SHUTDOWN;
                (void)pill_anim_start(PILL_ANIM_SHUTDOWN);
                return PILL_FSM_TICK_MS;
            }

            /* ①-4 手势分级只消费有效传感器样本 */
            pill_shake_update(g->sx, now_ms);
            if (pill_shake_fired() != 0u)
            {
                pill_sim_toggle_mode();
            }
            if (pill_shake_fired_app() != 0u)
            {
                pill_sim_app_action();
            }
        }
        else
        {
            pill_power_still_reset(now_ms); /* 失效期间不累计静止时间 */
            pill_shake_reset();             /* 恢复后从新样本开始识别，丢弃故障前半截手势 */
        }
    }

    /* ③ 状态体渲染：充电覆盖层优先于模拟本体 */
    if ((s_charge_active != 0u) && (s_charge_done == 0u))
    {
        (void)pill_anim_update(now_ms, cells);
        (void)pill_render_push(cells);
        return PILL_FSM_TICK_MS;
    }
    if (pill_sim_step(g, now_ms) == 0u)
    {
        const uint8_t *sim_cells = pill_sim_cells();
        if (sim_cells != NULL)
        {
            /* 亮度双通道（2026-10-19）：分级（液体/蜡烛）走 gamma 通道保层次；
             * 其余模式非亮即灭，走 PILL_ON_PWM 通道（大块满亮不刺眼） */
            if (pill_sim_mode_is_graded() != 0u)
            {
                (void)pill_render_push(sim_cells);
            }
            else
            {
                (void)pill_render_push_binary(sim_cells);
            }
        }
    }
    return pill_sim_next_period_ms(); /* ④ 液体 0=尽力而为 / 沙自适应 [20,200] */
}

/**
 * @brief      复位状态机为 BOOT 并起开机滚动
 * @param      无
 * @return     0 成功
 */
uint8_t pill_fsm_init(void)
{
    s_state          = PILL_STATE_BOOT;
    s_err_active     = 0u;
    s_err_code       = (uint8_t)PILL_FSM_ERROR_NONE;
    s_charge_active  = 0u;
    s_charge_done    = 0u;
    s_was_charging   = 0u;
    s_charge_start_ms = 0u;
    s_ship_fail_phase = 0u; /* 船运失败警示阶段随 init 一并复位（防御：init 若在
                             * 警示期内被重调，残留标志会让 SHUTDOWN 分支误走
                             * ERR 阶段；静态量仅上电清零不够严谨） */
    s_ship_fail_start_ms = 0u;

    pill_shake_reset();
    (void)pill_anim_start(PILL_ANIM_BOOT); /* 时间基线在首个 step 的 update 打点 */
    return 0;
}

/**
 * @brief      查询当前状态
 * @param      无
 * @return     当前状态
 */
pill_state_t pill_fsm_state(void)
{
    return s_state;
}

/**
 * @brief        推进一帧：事件采样 → 状态转移 → 状态体渲染
 * @param[in]    *g 指向本帧重力观测，不允许为 NULL
 * @param[in]    now_ms 当前毫秒时刻（HAL_GetTick 由 pill_app 注入）
 * @return       下一帧建议周期（ms）
 * @note 每帧只调用一次；ERR 优先级最高；g 为 NULL 时返回心跳保持调度
 */
uint32_t pill_fsm_step(const pill_gravity_t *g, uint8_t gravity_valid,
                       pill_fsm_error_t app_error, uint32_t now_ms)
{
    uint8_t cells[PILL_LED_COUNT];

    if (g == NULL)
    {
        return PILL_FSM_TICK_MS; /* 防御：观测缺失时保持心跳，不推进状态 */
    }

    switch (s_state)
    {
        case PILL_STATE_BOOT:
            /* 状态体：开机滚动（58ms/帧由 anim 内部门控） */
            if (pill_anim_update(now_ms, cells) == 0u)
            {
                (void)pill_render_push_binary(cells); /* 开机字幕二值：PILL_ON_PWM 通道 */
                return PILL_FSM_TICK_MS;
            }
            s_state = PILL_STATE_RUNNING; /* 转移：动画完成（本帧 anim 已输出全 0） */
            return 0u;                    /* 立即进入模拟帧 */

        case PILL_STATE_RUNNING:
            return pill_fsm_running(g, gravity_valid, app_error, now_ms);

        case PILL_STATE_SHUTDOWN:
            if (s_ship_fail_phase == 0u)
            {
                /* 状态体：关机动画（600ms 逐行熄） */
                if (pill_anim_update(now_ms, cells) == 0u)
                {
                    (void)pill_render_push_binary(cells); /* 关机动画二值：PILL_ON_PWM 通道 */
                    return PILL_FSM_TICK_MS;
                }
                /* 发船运前复查充电（2026-10-16 修复）：关机动画 600ms 期间可能
                 * 插入 USB；nPM1100 船运要求 VBUS 断开，在位发船运会引发反复
                 * 断电/被 VBUS 唤醒的开机循环。此时中止关机回 RUNNING —— 充电
                 * 覆盖层由下帧充电边沿自然拉起，拔出后经完整静止计时重新进船运 */
                if (pill_power_state() == PILL_PWR_CHARGING)
                {
                    PILL_LOG("[ship] abort: charging -> RUNNING\r\n");
                    s_state = PILL_STATE_RUNNING;
                    return 0u;
                }
                (void)pill_render_sleep(); /* 进船运前 LED 驱动低功耗 */
                {
                    uint8_t ship_ret = pill_power_ship();
                    if (ship_ret == 0u)
                    {
                        return PILL_FSM_TICK_MS; /* 理论不可达：0=船运接管（MCU 已断电） */
                    }
                    if (ship_ret == 2u)
                    {
                        /* 防御：复查与 ship 内检查之间插入 USB（亚毫秒竞态）
                         * → 撤销息屏回 RUNNING */
                        (void)pill_render_wakeup();
                        s_state = PILL_STATE_RUNNING;
                        return 0u;
                    }
                }
                /* 船运未生效（2026-10-15 真机：SHPACT 焊点开路）→ ERR 警示：
                 * 生产阶段=返修信号，用户=风险提醒；方案背景见
                 * 《功能扩展-故障兜底与低功耗唤醒.md》 */
                (void)pill_render_wakeup(); /* 撤销息屏，否则 ERR 不亮 */
                (void)pill_anim_start_error((uint8_t)PILL_FSM_ERROR_SHIP);
                s_ship_fail_start_ms = now_ms;
                s_ship_fail_phase    = 1u;
                return PILL_FSM_TICK_MS;
            }
            /* ERR 警示计时：到时 → 回 RUNNING。重置静止基线：警示等待时长不算
             * 静止，重试需重新静止一个完整窗口（否则回 RUNNING 立即再到期 →
             * 无人操作也反复重进 SHUTDOWN，2026-10-16 修复） */
            if ((uint32_t)(now_ms - s_ship_fail_start_ms) >= PILL_SHIP_FAIL_ERR_MS)
            {
                pill_anim_stop();
                s_ship_fail_phase = 0u;
                pill_power_still_reset(now_ms);
                PILL_LOG("[ship] warn done -> RUNNING (下轮静止到期重试)\r\n");
                s_state = PILL_STATE_RUNNING;
                return 0u; /* 立即进入模拟帧（与 BOOT→RUNNING 同语义） */
            }
            if (pill_anim_update(now_ms, cells) == 0u)
            {
                (void)pill_render_push_binary(cells); /* ERR 警示二值：PILL_ON_PWM 通道 */
            }
            return PILL_FSM_TICK_MS;

        default:
            s_state = PILL_STATE_BOOT;
            return PILL_FSM_TICK_MS;
    }
}
