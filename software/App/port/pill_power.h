/**
 * @file      pill_power.h
 * @brief     电源管理适配层头文件（CHG/ERR、静止计时、SHPACT 船运）
 * @version   1.4.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅接口）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>pill_power_ship 返回值化（1=船运未生效）供 fsm 触发 ERR 警示
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>新增 pill_power_still_reset；still_update 充电门控；ship 增加 2=充电中中止语义
 * <tr><td>2026/10/19  <td>1.3.0    <td>PixPill  <td>新增 pill_power_charging_filtered（100ms×16 位移位寄存器充电电平滤波，
 *                                                   快充满 CHG 抖动去抖；安全路径 pill_power_state/ship 保持原始电平）
 * <tr><td>2026/10/19  <td>1.4.0    <td>PixPill  <td>still_update 活动判据改固定 100ms 采样节拍差分（PILL_STILL_SAMPLE_MS，
 *                                                   阈值折算 7800）——与模式帧率解耦，各模式关机时间一致
 * </table>
 */

/*
 * pill_power.h — L2 硬件适配层，系统唯一碰 nPM1100 相关引脚的模块（规则 R4）
 *
 * 硬件事实（本板网表）：CHG→MCU、ERR→MCU（低电平有效）、SHPACT=PA7（已确认）、
 * 按键 SW1 只接 SHPHLD（硬件电源键，MCU 不可读）。
 * 职责：
 *   - pill_power_state()：CHG/ERR 电平采样（充电/故障事件源，fsm 每帧轮询）；
 *   - 静止计时：逐帧喂重力观测，每 100ms 采样窗口位移低于阈值累计，22s 到期请求关机；
 *     充电在位时冻结（视为活动，不进船运）；
 *   - pill_power_ship()：SHPACT 拉高 ≥200ms → VOUTB 关断 → MCU 自断电（不返回）；
 *     未生效返回 1 → fsm ERR 警示后重置基线回 RUNNING 下轮重试；充电在位返回
 *     2=中止回 RUNNING（兜底方案见功能扩展文档）。
 * 依赖边界：GPIO/HAL 依赖仅存在于 .c；时间由调用方注入（R3 思路，便于测试）。
 */
#ifndef APP_PILL_POWER_H
#define APP_PILL_POWER_H

#include <stdint.h>
#include "pill_gravity.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  电源状态枚举定义（CHG/ERR 组合）
 */
typedef enum
{
    PILL_PWR_OK = 0,     /**< 正常：未充电、无故障 */
    PILL_PWR_CHARGING,   /**< USB 插入充电中（CHG 低） */
    PILL_PWR_FAULT       /**< nPM1100 故障（ERR 低，最高优先级） */
} pill_power_state_t;

/**
 * @brief      初始化电源监测引脚（CHG/ERR 输入、SHPACT 输出低）
 * @param      无
 * @return     状态码（0 成功，1 失败；委托 npm1100_init）
 */
uint8_t pill_power_init(void);

/**
 * @brief      读取当前电源状态（CHG/ERR 电平，低=有效）
 * @param      无
 * @return     电源状态（FAULT 优先于 CHARGING；CHG/ERR 低电平有效）
 * @note 返回原始电平（不过滤）：ERR 即时响应、船运预检/中止等安全路径专用；
 *       fsm 充电边沿检测请用 pill_power_charging_filtered（2026-10-19）
 */
pill_power_state_t pill_power_state(void);

/**
 * @brief      查询滤波后的充电电平（fsm 充电边沿检测用）
 * @param[in]  now_ms 当前毫秒时刻（时间注入）
 * @return     1 确认充电中；0 确认未充电
 * @note 每 PILL_CHG_FILTER_MS(100ms) 采样一次 CHG 移入 PILL_CHG_FILTER_BITS
 *       (16) 位移位寄存器，连续 16 次全 1 → 确认充电、全 0 → 确认未充电，
 *       其余保持上一确认值 —— 快充满时 CHG 周期性抖动不再打断充电动画/静止
 *       门控（确认时延 1.6s；ERR 与船运安全检查不过滤）。
 */
uint8_t pill_power_charging_filtered(uint32_t now_ms);

/**
 * @brief        逐帧喂入重力观测，推进静止计时（每 100ms 采样窗口位移 < 阈值则累计）
 * @param[in]    *g 指向本帧重力观测，不允许为 NULL
 * @param[in]    now_ms 当前毫秒时刻（HAL_GetTick 注入）
 * @return       无（时间经参数注入；首帧只建基准）
 * @note 活动判据每 PILL_STILL_SAMPLE_MS(100ms) 采样一次（与模式帧率解耦，
 *       2026-10-19）：窗口内 |Δsx|+|Δsy| > PILL_STILL_DELTA_LSB(7800) 判活动。
 *       充电在位时冻结（视为活动）：不累计静止、不进船运（nPM1100 船运需
 *       VBUS 断开，2026-10-16 修复充电中反复船运/开机循环）
 */
void pill_power_still_update(const pill_gravity_t *g, uint32_t now_ms);

/**
 * @brief      查询静止超时（22s 到期 → 请求 SHUTDOWN）
 * @param      无
 * @return     标志
 *             - 0 未到期
 *             - 1 已到期（读取即消费，读后基准复位）
 */
uint8_t pill_power_still_expired(void);

/**
 * @brief       复位静止基线为当前时刻（重新累计完整静止窗口）
 * @param[in]    now_ms 当前毫秒时刻
 * @return       无
 * @note fsm 在船运失败警示结束/船运中止/FAULT 清除时调用：保证「下轮静止
 *       到期重试」需重新静止一个完整窗口，而非立即重触发（2026-10-16）
 */
void pill_power_still_reset(uint32_t now_ms);

/**
 * @brief       进入船运模式：SHPACT 拉高并保持，等待 VOUTB 关断自断电
 * @param       无
 * @return      状态码
 *              - 0 = 船运已接管（实际不返回的理论值）
 *              - 1 = 船运未生效（SHPACT 已恢复低电平），fsm 据此显示 ERR 警示
 *              - 2 = 充电在位中止（VBUS 在位不发船运），fsm 据此回 RUNNING
 * @note 仅允许被 fsm 的 SHUTDOWN 尾声调用；SHPACT 需保持 ≥ tactiveToShip(200ms)
 */
uint8_t pill_power_ship(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_POWER_H */
