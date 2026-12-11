/**
 * @file      pill_shake.h
 * @brief     摇晃手势检测头文件（双阈值分级：轻摇=应用内操作，重摇=模式切换）
 * @version   1.1.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅接口）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>手势分工整改：半程轻摇（PILL_SHAKE_FLIPS_APP）触发应用内操作，全程序重摇照旧切模式
 * </table>
 */

/*
 * pill_shake.h — L3 纯逻辑：原版摇晃手势算法的 C 化（cpp_main gestureDetect）+ 双阈值分级
 *
 * 算法（原版语义保留，阈值换算见 pill_config.h）：
 *   - |sx| > PILL_SHAKE_THR_LSB 视为有效方向信号；
 *   - 方向翻转计数 +1，PILL_SHAKE_WINDOW_MS(620ms) 内：
 *       达 PILL_SHAKE_FLIPS_APP(=PILL_SHAKE_FLIPS/2=4) 次 → 轻摇触发（计数不清零，继续数）；
 *       达 PILL_SHAKE_FLIPS(8) 次 → 重摇触发并整体清零；
 *   - 超时计数清零。
 * 手势分工（2026-10-16 定稿）：轻摇 = 应用内操作（蛇开局/重开、生命重播），
 * 重摇 = 模式切换（永远切模式）。重摇必先路过轻摇：RUNNING 不响应轻摇，
 * 其余相位轻摇先动一下再被重摇切走，净效果仍是切换，逐态无害。
 * 依赖边界：仅 <stdint.h>，时间由调用方注入（规则 R3，宿主可测）。
 * 单元测试：test/pill_shake_host_test.c（时序注入，宿主可测）。
 */
#ifndef APP_PILL_SHAKE_H
#define APP_PILL_SHAKE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief      复位手势状态（清计数与窗口起点）
 * @param      无
 * @return     无（时间经参数注入，宿主可测） */
void pill_shake_reset(void);

/**
 * @brief        逐帧喂入 X 轴等效原始值，推进手势状态机
 * @param[in]    sx X 轴等效 LSB（pill_gravity_t.sx）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无（触发经 pill_shake_fired 消费）
 */
void pill_shake_update(int16_t sx, uint32_t now_ms);

/**
 * @brief      查询本帧是否触发重摇（读取即消费：读后自动清零）
 * @param      无
 * @return     标志
 *             - 0 未触发
 *             - 1 已触发一次模式切换（读取即消费，读后清零）
 */
uint8_t pill_shake_fired(void);

/**
 * @brief      查询本帧是否触发轻摇（读取即消费：读后自动清零）
 * @param      无
 * @return     标志
 *             - 0 未触发
 *             - 1 已触发一次应用内操作（计数半程达标；读取即消费，读后清零）
 */
uint8_t pill_shake_fired_app(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_SHAKE_H */
