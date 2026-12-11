/**
 * @file      pill_fsm.h
 * @brief     应用状态机头文件（BOOT/RUNNING/SHUTDOWN，唯一编排器）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅接口）
 * </table>
 */

/*
 * pill_fsm.h — L4 应用编排：全系统唯一的编排器（ADR-A3）
 *
 * 落实原版规则“状态切换仅在主循环入口判断”，pill_fsm_step 固定顺序：
 *   ① 事件采样，优先级 ERR > 充电插入 > 静止到期 > 手势；
 *   ② 状态转移（唯一转移点）：
 *      BOOT ─动画完成→ RUNNING
 *      RUNNING ─ERR→ 覆盖层（暂停模拟闪 ERR，清除后恢复）
 *      RUNNING ─充电插入→ 覆盖层（充电动画 4s，后返回）
 *      RUNNING ─静止 22s→ SHUTDOWN
 *      SHUTDOWN ─关机动画完→ pill_power_ship() 进船运（不返回）
 *   ③ 状态体渲染：BOOT→anim；RUNNING→pill_sim_step（或覆盖层 anim）；
 *      SHUTDOWN→anim；
 *   ④ 返回下一帧周期（供 pill_app 节拍）。
 * 依赖：L2（gravity/render/power 类型与入口）+ L3（sim/shake/anim）。
 * fsm 不读硬件寄存器、不调 HAL_GetTick（时间经参数注入，R3 思路）。
 */
#ifndef APP_PILL_FSM_H
#define APP_PILL_FSM_H

#include <stdint.h>
#include "pill_gravity.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  设备状态枚举定义（主状态，与原版状态图一致）
 */
typedef enum
{
    PILL_STATE_BOOT = 0,   /**< 开机动画 */
    PILL_STATE_RUNNING,    /**< 物理模拟（含充电/ERR 时间驱动覆盖层） */
    PILL_STATE_SHUTDOWN    /**< 关机动画 → 进船运 */
} pill_state_t;

/**
 * @brief  屏幕故障码（显示为 ERn）
 */
typedef enum
{
    PILL_FSM_ERROR_NONE = 0,
    PILL_FSM_ERROR_GRAVITY = 1, /**< SC7A20H 失联或恢复失败 */
    PILL_FSM_ERROR_POWER = 2,   /**< nPM1100 ERR 有效 */
    PILL_FSM_ERROR_SHIP = 3     /**< SHPACT 船运未生效 */
} pill_fsm_error_t;

/**
 * @brief      初始化状态机（进入 BOOT，复位各事件源）
 * @param      无
 * @return     状态码（0 成功，1 失败；已复位状态并起开机动画）
 */
uint8_t pill_fsm_init(void);

/**
 * @brief      查询当前状态
 * @param      无
 * @return     当前状态
 */
pill_state_t pill_fsm_state(void);

/**
 * @brief        推进一帧：事件采样 → 状态转移 → 状态体渲染
 * @param[in]    *g 指向本帧重力观测，不允许为 NULL
 * @param[in]    gravity_valid 重力样本是否有效；无效时冻结静止/摇晃判定
 * @param[in]    app_error 应用层故障码（NONE 或 GRAVITY）
 * @param[in]    now_ms 当前毫秒时刻（HAL_GetTick 由 pill_app 注入）
 * @return       下一帧建议周期（ms）
 * @note 每帧只调用一次；ERR 优先级最高
 */
uint32_t pill_fsm_step(const pill_gravity_t *g, uint8_t gravity_valid,
                       pill_fsm_error_t app_error, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_FSM_H */
