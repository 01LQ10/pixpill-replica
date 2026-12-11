/**
 * @file      pill_anim.h
 * @brief     动画播放器头文件（开机/关机/充电/ERR，时间驱动）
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
 * pill_anim.h — L3 纯逻辑：原版 PixPillAnim 的 C 化（时间驱动，HAL_GetTick 注入）
 *
 * 职责：管理四类动画的播放进度，输出 0..63 亮度等级到 cells[96]（ADR-A2 显示总线），
 * 由 fsm 拿到后经 pill_render_push 上屏——动画不直接碰屏（规则 R1/R4）。
 * 与原版差异（已确认的裁剪决策）：
 *   - 砍掉 LED_STATUS 呼吸灯部分（本板无独立指示灯），充电只剩矩阵电池图案；
 *   - 与原版一致：动画按时间推进（开机 58ms/帧 × 42 帧 ≈2436ms、
 *     关机逐行熄、充电 4s、ERR 250ms on/off）。
 * 依赖边界：仅 <stdint.h> 与 L1 的 pill_geometry.h（规则 R3，宿主可测）。
 */
#ifndef APP_PILL_ANIM_H
#define APP_PILL_ANIM_H

#include <stdint.h>
#include "pill_brightness.h"
#include "pill_geometry.h" /* PILL_LED_COUNT */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  动画标识枚举定义
 */
typedef enum
{
    PILL_ANIM_BOOT = 0,   /**< 开机滚动字幕（42 帧 ≈2436ms） */
    PILL_ANIM_SHUTDOWN,   /**< 关机动画（全亮 → 逐行熄灭） */
    PILL_ANIM_CHARGE,     /**< 充电动画（电池图案，播 4s 后由 fsm 停止） */
    PILL_ANIM_ERR         /**< 故障闪烁（250ms on/off） */
} pill_anim_id_t;

/**
 * @brief      启动指定动画（重置进度，时间基线在首个 update 时建立）
 * @param[in]  id 动画标识
 * @return     状态码
 *             - 0 成功
 *             - 1 无效 id 或失败
 */
uint8_t pill_anim_start(pill_anim_id_t id);

/**
 * @brief      启动带编号的 ERn 故障闪烁
 * @param[in]  code 单位数错误码（1..9）
 * @return     0 成功；1 错误码非法
 */
uint8_t pill_anim_start_error(uint8_t code);

/**
 * @brief      停止当前动画（ERR/充电覆盖层结束时由 fsm 调用）
 * @param      无
 * @return     无（未激活时为无操作）
 */
void pill_anim_stop(void);

/**
 * @brief      查询是否有动画在播
 * @param      无
 * @return     标志（1 = 播放中，0 = 无）
 */
uint8_t pill_anim_active(void);

/**
 * @brief        推进动画并输出当前帧
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @param[out]   *out 指向 96 字节输出缓冲（LED 索引序），不允许为 NULL
 * @return       进度码
 *                - 0 仍在进行中
 *                - 1 已完成（本帧为最后一帧，已自动停止；ERR/充电不会自终止）
 * @note 调用前无需 start；未激活时直接写全 0 并返回 1
 */
uint8_t pill_anim_update(uint32_t now_ms, uint8_t out[PILL_LED_COUNT]);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_ANIM_H */
