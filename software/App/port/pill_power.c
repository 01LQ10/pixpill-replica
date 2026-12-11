/**
 * @file      pill_power.c
 * @brief     电源管理适配层源文件（CHG/ERR、静止计时、SHPACT 船运）
 * @version   1.7.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>架构骨架，函数体为占位
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P6 落地：npm1100 直连（IO 初始化 + 电平采样 + 静止计时 + 船运序列）
 * <tr><td>2026/10/15  <td>1.2.0    <td>PixPill  <td>PILL_POWER_EN 开关：nPM1100 未使用阶段整段编译剔除，退化为安全桩（nPM1100 直连实现原样保留在 #if 内）
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>ship 失败返回错误码 + [ship] 日志；移除 for(;;) STOP 死循环兜底（原码注释保留），ERR 警示改由 fsm 编排
 * <tr><td>2026/10/16  <td>1.4.0    <td>PixPill  <td>初始化状态日志上移至此（原 npm1100.c printf 裁剪，走 PILL_LOG 统一门控）
 * <tr><td>2026/10/16  <td>1.5.0    <td>PixPill  <td>修复充电中反复进船运/开机循环：静止计时充电门控；新增 pill_power_still_reset；ship 废弃阻塞等拔出改返回 2=中止
 * <tr><td>2026/10/19  <td>1.6.0    <td>PixPill  <td>充电电平滤波：新增 pill_power_charging_filtered（100ms×16 位移位寄存器，
 *                                                   全 0/全 1 才确认切换）——快充满 CHG 抖动不再打断充电动画/静止门控；
 *                                                   仍安全路径（ERR 即时、船运预检/中止）保持原始电平不过滤
 * <tr><td>2026/10/19  <td>1.7.0    <td>PixPill  <td>静止差分改固定采样节拍（PILL_STILL_SAMPLE_MS 100ms，prev 仅在
 *                                                   采样时刻更新）：与各模式帧率解耦 —— 修液体/沙全速帧（1~3ms）
 *                                                   差分过小误判静止（手持也准时关机）、20ms 帧偏敏感的不一致
 * </table>
 */

/*
 * pill_power.c — L2 硬件适配层（唯一碰 nPM1100 相关引脚的模块）
 *
 * PILL_POWER_EN = 0（当前调试阶段，nPM1100 未使用）：
 *   本文件编译为一组安全桩 —— init 恒成功且不碰任何引脚；state 恒 OK（CHG/ERR
 *   悬空不会误触发充电动画/ERR 覆盖层）；静止计时不推进（永不转 SHUTDOWN，规避
 *   无 PMIC 时 ship 后 MCU 无法断电的死路）；ship 为空。npm1100 符号不再被引用，
 *   BSP/nPM1100 整体不进固件镜像。恢复方法：pill_config.h 置 PILL_POWER_EN=1。
 *
 * PILL_POWER_EN = 1（以下为原实现语义）：
 *   IO 初始化与电平采样全部委托 BSP/nPM1100（npm1100_init 内完成 CHG=PA6/
 *   ERR=PA12 内部上拉输入、SHPACT=PA7 输出低；按既定决策直连 HAL，不做二次封装）。
 *   静止判定（R3 时间注入）：逐帧喂 sx/sy，每 PILL_STILL_SAMPLE_MS(100ms) 采样
 *   一次，窗口内 |Δsx|+|Δsy| > PILL_STILL_DELTA_LSB(7800) 即视为活动中并刷新基准
 *   时刻（固定节拍与模式帧率解耦，2026-10-19）；now - 基准 > PILL_STILL_MS(22s) 到期。
 *   船运（原版 enterSleep 语义，呼吸灯已裁掉）：USB 在位立即中止（返回 2）→
 *     npm1100_enter_ship_mode（SHPACT 低100ms→高1000ms，生效即断电不返回）
 *     → 未生效返回 1（SHPACT 已在 npm1100 内恢复低电平），fsm 转 ERR 警示后回
 *       RUNNING 下轮重试；原“保持 SHPACT 高进 STOP”兜底因真机死锁已移除
 *       （2026-10-15 案例，详见《功能扩展-故障兜底与低功耗唤醒.md》）。
 *   禁止在本文件之外直接操作这三个引脚（规则 R4）。
 */
#include "pill_power.h"
#include "pill_config.h"
#include "npm1100.h"
#include "main.h" /* HAL_Delay / HAL_SuspendTick / HAL_PWR_EnterSTOPMode */
#include <stddef.h>

#if PILL_POWER_EN

/* ---- 静止计时状态（时间经参数注入，便于宿主测试） ---- */
static uint32_t s_last_active_ms; /**< 最后一次“活动”时刻 */
static uint32_t s_now_ms;         /**< 最近一次 still_update 的时刻（供查询侧使用） */
static uint32_t s_last_sample_ms; /**< 上次静止差分采样时刻（固定节拍，与模式帧率解耦） */
static int16_t  s_prev_sx;        /**< 上次采样时刻 sx */
static int16_t  s_prev_sy;        /**< 上次采样时刻 sy */
static uint8_t  s_has_prev;       /**< 首帧标志（首帧只建基准，不判活动） */

/* ---- 充电电平滤波状态（2026-10-19：快充满 CHG 抖动去抖） ---- */
#define CHG_FILTER_FULL ((uint16_t)((1ul << PILL_CHG_FILTER_BITS) - 1u)) /**< 寄存器全 1 值 */
static uint16_t s_chg_reg;     /**< 移位寄存器：每采样周期左移 1 位并存入原始电平 */
static uint8_t  s_chg_level;   /**< 滤波输出电平（仅全 1/全 0 时改变，中间态保持） */
static uint32_t s_chg_last_ms; /**< 上次采样时刻 */

/**
 * @brief       充电电平滤波轮询（每 PILL_CHG_FILTER_MS 采样一次 CHG 移入寄存器）
 * @param[in]    now_ms 当前毫秒时刻
 * @return       滤波后的充电电平（1=确认充电中；0=确认未充电）
 * @note 快充满时 nPM1100 CHG 会在充电/截止间抖动（电池检测重试窗口），原始
 *       电平直通会让 fsm 充电边沿反复触发（动画重播/静止门控抖动）。16 位
 *       移位寄存器要求连续 16 次采样一致才确认切换（确认时延 1.6s），中间
 *       状态保持上一确认值。首次调用前由 pill_power_init 预置初值（开机即
 *       插 USB 时不经历 1.6s 确认延迟）。
 */
static uint8_t chg_filter_poll(uint32_t now_ms)
{
    if ((uint32_t)(now_ms - s_chg_last_ms) >= PILL_CHG_FILTER_MS)
    {
        uint8_t raw = (npm1100_is_charging() != 0u) ? 1u : 0u;

        s_chg_reg = (uint16_t)((uint16_t)(s_chg_reg << 1) | (uint16_t)raw);
        if (s_chg_reg == CHG_FILTER_FULL)
        {
            s_chg_level = 1u;
        }
        else if (s_chg_reg == 0x0000u)
        {
            s_chg_level = 0u;
        }
        /* 其余情况：保持上一确认值（抖动不切换） */
        s_chg_last_ms = now_ms;
    }
    return s_chg_level;
}

/**
 * @brief      初始化电源子系统（nPM1100 IO：CHG/ERR 上拉输入、SHPACT 输出低）
 * @param      无
 * @return     0 成功；1 失败
 */
uint8_t pill_power_init(void)
{
    s_has_prev        = 0u;
    s_last_active_ms  = 0u;
    s_now_ms          = 0u;
    s_last_sample_ms  = 0u;
    if (npm1100_init() != 0u)
    {
        return 1u;
    }
    /* 充电滤波预置：按当前原始电平填满寄存器 —— 开机即插 USB 立即识别为
     * 充电中，不经历 16 次×100ms 确认延迟 */
    {
        uint8_t chg_raw = (npm1100_is_charging() != 0u) ? 1u : 0u;

        s_chg_reg     = (chg_raw != 0u) ? CHG_FILTER_FULL : 0x0000u;
        s_chg_level   = chg_raw;
        s_chg_last_ms = 0u;
    }
    /* 初始化状态日志（2026-10-16 自 npm1100.c 上移至此：BSP 去 printf 依赖，
       日志统一受 pill_config.h 的 PILL_DEBUG_LOG 总开关控制） */
    PILL_LOG("[pwr] init ok (charging=%u, fault=%u)\r\n",
             (unsigned)npm1100_is_charging(), (unsigned)npm1100_is_fault());
    return 0u;
}

/**
 * @brief        采样 CHG/ERR 电平组合（fsm 每帧轮询）
 * @param        无
 * @return       电源状态枚举（FAULT 优先于 CHARGING）
 * @note CHG/ERR 低电平有效，高阻时由 MCU 内部上拉读高。
 *       本接口返回原始电平（不过滤）——ERR 即时响应、船运预检/中止等安全
 *       路径专用；充电动画边沿与静止门控请用 pill_power_charging_filtered
 *       （2026-10-19：快充满 CHG 抖动去抖）。
 */
pill_power_state_t pill_power_state(void)
{
    if (npm1100_is_fault() != 0u)
    {
        return PILL_PWR_FAULT;
    }
    if (npm1100_is_charging() != 0u)
    {
        return PILL_PWR_CHARGING;
    }
    return PILL_PWR_OK;
}

/**
 * @brief        查询滤波后的充电电平（fsm 充电边沿检测用）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       1 确认充电中；0 确认未充电
 * @note 每 PILL_CHG_FILTER_MS(100ms) 采样一次 CHG 移入 16 位移位寄存器，
 *       连续 16 次全 1 → 确认充电、全 0 → 确认未充电，其余保持上一确认值
 *       —— 快充满时 CHG 周期性抖动不再打断充电动画/静止门控。插拔仍即时
 *       性由本接口牺牲（确认时延 1.6s）；ERR 与船运安全检查不过滤。
 */
uint8_t pill_power_charging_filtered(uint32_t now_ms)
{
    return chg_filter_poll(now_ms);
}

/**
 * @brief        逐帧喂重力观测，推进静止计时
 * @param[in]    g 当前帧观测（BMA530 等效 LSB 判活动，不看死区后的 0）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无
 * @note 活动判据（2026-10-19 起与模式帧率解耦）：每 PILL_STILL_SAMPLE_MS(100ms)
 *       采样一次，窗口内 |Δsx|+|Δsy| > PILL_STILL_DELTA_LSB(7800) → 复位基准
 *       （阈值 = 原版 1250@16ms 帧间差分的等效速度折算至 100ms 窗口，待真机
 *       标定）。旧行为逐帧差分：同一阈值在液体/沙全速帧（1~3ms）下同等振动
 *       帧间位移过小、永远够不到（手持也准时关机），20ms 帧模式又偏敏感
 *       （微晃续命）→ 各模式关机时间不一致。
 */
void pill_power_still_update(const pill_gravity_t *g, uint32_t now_ms)
{
    int32_t dx;
    int32_t dy;

    if (g == NULL)
    {
        return;
    }
    s_now_ms = now_ms;

    if (s_has_prev == 0u)
    {
        /* 首帧：建立基准与差分基线（BOOT→RUNNING 后的第一帧即触发） */
        s_has_prev       = 1u;
        s_last_active_ms = now_ms;
        s_last_sample_ms = now_ms;
        s_prev_sx        = g->sx;
        s_prev_sy        = g->sy;
        return;
    }

    /* 充电中视为活动：冻结静止基准（2026-10-16 修复）—— 原实现不看充电，
     * 充电在位照样静止到期进 SHUTDOWN→船运；nPM1100 船运要求 VBUS 断开且
     * 放电到 VBUSMIN 以下（手册 §3），在位发船运 = 未生效或断电即被 VBUS
     * 唤醒 → 真机复现「反复进船运 + 反复开机」循环。拔出 USB 后下一帧起
     * 重新累计完整静止窗口。2026-10-19 起走滤波电平：快充满 CHG 抖动的
     * 瞬时低谷不再释放门控（滤波确认未充电需连续 16 次×100ms 低电平） */
    if (chg_filter_poll(now_ms) != 0u)
    {
        s_last_active_ms = now_ms;
        s_last_sample_ms = now_ms; /* 充电期间差分无意义：采样窗口对齐复位 */
        s_prev_sx        = g->sx;
        s_prev_sy        = g->sy;
        return;
    }

    /* 固定采样节拍（2026-10-19）：每 PILL_STILL_SAMPLE_MS 才做一次差分，
     * prev 仅在采样时刻更新 —— 差分窗口恒等于采样周期，与各模式帧率解耦 */
    if ((uint32_t)(now_ms - s_last_sample_ms) < PILL_STILL_SAMPLE_MS)
    {
        return; /* 采样间隔未到：保持上次采样基线 */
    }
    s_last_sample_ms = now_ms;

    dx = (int32_t)g->sx - (int32_t)s_prev_sx;
    dy = (int32_t)g->sy - (int32_t)s_prev_sy;
    if (dx < 0)
    {
        dx = -dx;
    }
    if (dy < 0)
    {
        dy = -dy;
    }
    if ((dx + dy) > (int32_t)PILL_STILL_DELTA_LSB)
    {
        s_last_active_ms = now_ms; /* 有运动：刷新 22s 基准 */
    }
    s_prev_sx = g->sx;
    s_prev_sy = g->sy;
}

/**
 * @brief        查询静止是否已到期（22s）
 * @param        无
 * @return       1 到期（读取即消费，读后基准复位为当前时刻，避免重复触发）；0 未到期
 * @note fsm 在 RUNNING 每帧调用；尚未建立基线（首帧前）恒返回 0。
 */
uint8_t pill_power_still_expired(void)
{
    if (s_has_prev == 0u)
    {
        return 0u;
    }
    /* uint32 差值减法可安全跨越 tick 回绕 */
    if ((uint32_t)(s_now_ms - s_last_active_ms) >= PILL_STILL_MS)
    {
        s_last_active_ms = s_now_ms; /* 消费：重新起算 */
        return 1u;
    }
    return 0u;
}

/**
 * @brief        复位静止基线为当前时刻（重新累计完整静止窗口）
 * @param[in]    now_ms 当前毫秒时刻
 * @return       无
 * @note fsm 在船运失败警示结束/船运中止/FAULT 清除时调用（2026-10-16 修复：
 *       否则 ERR 警示 10s 等待时长被计入下一静止窗口，回 RUNNING 立即再到期
 *       → 无人操作也反复重进 SHUTDOWN→船运）
 */
void pill_power_still_reset(uint32_t now_ms)
{
    s_now_ms         = now_ms;
    s_last_active_ms = now_ms;
    s_last_sample_ms = now_ms; /* 差分窗口同步对齐：重新累计完整静止窗口 */
}

/**
 * @brief      进入船运模式：SHPACT 拉高 ≥200ms → VOUTB 关断 → MCU 自断电
 * @param      无
 * @return     状态码
 *             - 0 = 船运已接管（实际不返回，理论值）
 *             - 1 = 船运未生效（返回即失败）
 *             - 2 = 充电在位中止（VBUS 在位不发船运）
 * @note 仅允许被 fsm 的 SHUTDOWN 尾声调用。USB 在位不发船运（nPM1100 船运要求
 *       VBUS 断开且放电到 VBUSMIN 以下，手册 §3）——2026-10-16 真机复现：原
 *       “阻塞等拔出”被 CHG 电平窗口穿过（电池检测 500ms 重试期间短暂读 0），
 *       在位发船运 → 反复进船运/开机循环；现改为返回 2=中止，fsm 回 RUNNING，
 *       拔出后经完整静止计时再进船运。原“未生效 → for(;;) STOP”兜底于
 *       2026-10-16 移除：2026-10-15 真机 ship 未生效（初判 SHPACT 焊点开路）时
 *       该循环导致设备不运行、不断电、无法烧录，只能拔电池恢复；现改为返回
 *       失败码，由 fsm 显示 ERR 警示（生产返修信号/用户风险提醒），完整低功耗
 *       休眠唤醒兜底见仓库根目录《功能扩展-故障兜底与低功耗唤醒.md》。
 */
uint8_t pill_power_ship(void)
{
    /* USB 在位立即中止（fsm 已在发船运前复查过一次，此处为防御双保险） */
    if (npm1100_is_charging() != 0u)
    {
        PILL_LOG("[ship] abort: charging\r\n");
        return 2u;
    }

    /* ---- 原阻塞等拔出（2026-10-16 移除：冻结整个状态机且可被 CHG 抖动
      窗口穿过，语义改为上方立即中止。恢复方法：放开下面循环并删掉上方
      return 2 分支） ----
    uint8_t waited = 0u;
    while (npm1100_is_charging() != 0u)
    {
        if (waited == 0u)
        {
            PILL_LOG("[ship] wait USB unplug\r\n");
            waited = 1u;
        }
        HAL_Delay(50);
    }
    ---- 恢复区结束 ---- */

    /* 船运序列：SHPACT 低 100ms → 高 1000ms；生效则 MCU 中途断电，不会走到下面 */
    PILL_LOG("[ship] enter ship\r\n");
    npm1100_enter_ship_mode();
    PILL_LOG("[ship] FAILED (SHPACT 序列后仍未断电，返回 fsm 转 ERR 警示)\r\n");

    /* ---- 原 STOP 兜底（2026-10-16 移除；真机死锁风险。恢复方法：放开下方循环） ----
    for (;;)
    {
        printf("power bug\n");
        HAL_SuspendTick();
        HAL_PWR_EnterSTOPMode(PWR_MAINREGULATOR_ON, PWR_STOPENTRY_WFI);
        HAL_ResumeTick();
    }
    ---- 恢复区结束 ---- */
    return 1u;
}

#else /* PILL_POWER_EN = 0：nPM1100 未使用阶段 —— 安全桩（不碰任何引脚） */

/**
 * @brief      初始化电源子系统（桩：恒成功，不初始化 nPM1100 引脚）
 * @param      无
 * @return     0 恒成功
 */
uint8_t pill_power_init(void)
{
    return 0u;
}

/**
 * @brief        读取电源状态（桩：恒 OK，CHG/ERR 悬空不会误触发 fsm 事件）
 * @param        无
 * @return       PILL_PWR_OK 恒定
 */
pill_power_state_t pill_power_state(void)
{
    return PILL_PWR_OK;
}

/**
 * @brief        滤波充电电平（桩：恒 0 —— 桩状态恒 OK，不存在充电事件）
 * @param[in]    now_ms 当前毫秒时刻（未使用）
 * @return       0 恒定
 */
uint8_t pill_power_charging_filtered(uint32_t now_ms)
{
    (void)now_ms;
    return 0u;
}

/**
 * @brief        静止计时（桩：不推进 —— 永不转 SHUTDOWN，规避无 PMIC 断电死路）
 * @param[in]    g 当前帧观测（未使用）
 * @param[in]    now_ms 当前毫秒时刻（未使用）
 * @return       无
 */
void pill_power_still_update(const pill_gravity_t *g, uint32_t now_ms)
{
    (void)g;
    (void)now_ms;
}

/**
 * @brief        查询静止超时（桩：恒未到期）
 * @param        无
 * @return       0 恒定
 */
uint8_t pill_power_still_expired(void)
{
    return 0u;
}

/**
 * @brief        复位静止基线（桩：空操作 —— 静止计时本就不推进）
 * @param[in]    now_ms 当前毫秒时刻（未使用）
 * @return       无
 */
void pill_power_still_reset(uint32_t now_ms)
{
    (void)now_ms;
}

/**
 * @brief      船运（桩：不执行；PILL_POWER_EN=0 时 fsm 永远到不了 SHUTDOWN）
 * @param      无
 * @return     0 恒定（无 PMIC，不存在失败路径）
 */
uint8_t pill_power_ship(void)
{
    return 0u;
}

#endif /* PILL_POWER_EN */
