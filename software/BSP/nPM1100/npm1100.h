/**
 * @file      npm1100.h
 * @brief     nPM1100 电源管理芯片板级支持头文件（IO 初始化与电源事件判断）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（GPIO 初始化 + 电源事件判断）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>enter_ship_mode 失败返回前恢复 SHPACT 低电平；@note 更新失败语义
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>裁剪零调用者的 poll_events/EVT 机制与 NPM1100_DEBUG_LOG（声明注释保留，见 npm1100.c 恢复区）
 * </table>
 */

/*
 * npm1100.h — nPM1100 板级支持（本板该芯片无数字接口，全部经 GPIO 交互）
 *
 * 硬件事实（网表 Netlist_Schematic1_2026-10-06 + EasyEDA 符号 PY32F030F28U6TR 实证）：
 *   - CHG    → U3.8  ↔ MCU U6.2 = PA6；充电激活时 nPM 灌 5mA（低电平有效），
 *     禁用时高阻 —— 板上无外部上拉电阻，MCU 侧必须开内部上拉（手册 §6.2.9）；
 *   - ERR    → U3.10 ↔ MCU U6.5 = PA12；故障激活时低电平，电气特性同 CHG；
 *   - SHPACT → U3.6  ↔ MCU U6.3 = PA7（已确认）；nPM 侧有 500kΩ 内部下拉，
 *     拉高 ≥ tactiveToShip(200ms) 且 VBUS 断开、SHPPHLD 保持高 → 进入船运模式，
 *     VOUTB 关断、MCU 随之断电。
 *
 * 设计约定（与 BSP 其它包不同，按需求直调 HAL、不做 interface 解耦）：
 *   - 电平判断收敛在本模块（npm1100_is_charging / npm1100_is_fault），上层只消费结果；
 *   - 原“边沿事件位掩码”机制（npm1100_poll_events / NPM1100_EVT_*）2026-10-16
 *     代码整理裁剪：全仓零调用者（fsm 用上层电平自行做充电边沿、FAULT 电平驱动
 *     ERR 覆盖层）—— 声明/宏以 #if 0 注释保留，实现恢复区见 npm1100.c。
 */
#ifndef BSP_NPM1100_H
#define BSP_NPM1100_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 原 BSP 自带日志开关 NPM1100_DEBUG_LOG（2026-10-16 裁剪：唯一消费者
   npm1100_init 的初始化 printf 已上移 App 层 pill_power_init，本模块不再
   打印。恢复 = 放开下方 #if 0 区域，并恢复 npm1100.c 内 printf 调用） */
#if 0
/**
 * 调试日志开关（BSP 自带，不反向依赖 App 的 pill_config.h）：
 * 1 = printf 初始化等日志；0 = 编译期剔除。可由编译器 -DNPM1100_DEBUG_LOG=0 覆盖。
 * App 层的统一开关见 pill_config.h 的 PILL_DEBUG_LOG（两者相互独立）。
 */
#ifndef NPM1100_DEBUG_LOG
#define NPM1100_DEBUG_LOG 1
#endif
#endif /* #if 0（原 NPM1100_DEBUG_LOG） */

/* 原电源事件位掩码（2026-10-16 随 poll_events 裁剪，恢复见 npm1100.c 恢复区） */
#if 0
/** @name 电源事件位掩码（npm1100_poll_events 返回值，可按位或组合） */
/**@{*/
#define NPM1100_EVT_NONE       0x00u /**< 无事件 */
#define NPM1100_EVT_CHARGE_ON  0x01u /**< 开始充电（CHG 由高变低，USB 插入） */
#define NPM1100_EVT_CHARGE_OFF 0x02u /**< 停止充电（CHG 由低变高，USB 拔出） */
#define NPM1100_EVT_FAULT_ON   0x04u /**< 故障出现（ERR 由高变低） */
#define NPM1100_EVT_FAULT_OFF  0x08u /**< 故障清除（ERR 由低变高；手册：断开并重连 VBUS 后清除） */
/**@}*/
#endif /* #if 0（原 NPM1100_EVT_*） */

/**
 * @brief      初始化 nPM1100 相关 IO（CHG/ERR 上拉输入、SHPACT 输出低）
 * @param      无
 * @return     状态码
 *             - 0 成功
 *             - 1 失败（当前实现恒为 0，HAL 配置无失败路径）
 * @note 开 GPIOA 时钟；SHPACT 先写 ODR 低再切输出，避免起始高脉冲。
 *       原“记录 CHG/ERR 电平作边沿基准 + printf 状态行”已于 2026-10-16 裁剪
 *       （恢复区见 npm1100.c；初始化日志上移 App 层 pill_power_init）
 */
uint8_t npm1100_init(void);

/**
 * @brief      查询是否正在充电
 * @param      无
 * @return     标志
 *             - 0 未充电
 *             - 1 充电中（CHG 低电平）
 */
uint8_t npm1100_is_charging(void);

/**
 * @brief      查询是否存在充电故障
 * @param      无
 * @return     标志
 *             - 0 无故障
 *             - 1 故障中（ERR 低电平）
 */
uint8_t npm1100_is_fault(void);

/* 原 npm1100_poll_events 声明（2026-10-16 裁剪：全仓零调用者，实现恢复区见
   npm1100.c；配套 NPM1100_EVT_* 宏组同批以 #if 0 保留于文件上部） */
#if 0
/**
 * @brief      轮询电源边沿事件（每帧调用一次）
 * @param      无
 * @return     事件位掩码（NPM1100_EVT_* 按位或组合；无事件返回 NPM1100_EVT_NONE）
 * @note 读取即更新边沿基准：同一次调用内出现的多个事件同时返回，
 *       由调用方按自身优先级裁决；首次调用以 npm1100_init 时的电平为基准
 */
uint8_t npm1100_poll_events(void);
#endif /* #if 0（原 npm1100_poll_events） */

/**
 * @brief      进入船运模式：SHPACT 低 100ms → 拉高并保持
 * @param      无
 * @return     无（仅失败路径返回：返回即代表船运未生效）
 * @note 船运生效（VBUS 断开）时 VOUTB 关断、MCU 断电，本函数不返回；
 *       若返回说明船运未生效（焊点开路/VBUS 未放完等），此时已恢复 SHPACT
 *       低电平撤销激活，调用方转入 ERR 警示（勿再进 STOP 兜底 —— 2026-10-15
 *       真机死锁案例，见《功能扩展-故障兜底与低功耗唤醒.md》）。
 *       手册注意：激活前 VBUS 需放电到 VBUSMIN 以下（序列沿用原版固件）
 */
void npm1100_enter_ship_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_NPM1100_H */
