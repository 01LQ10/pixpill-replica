/**
 * @file      pill_app.h
 * @brief     应用入口头文件（模块装配 + 帧循环）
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
 * pill_app.h — L4/L5 应用入口：唯一的 while(1) 与帧节拍（ADR-A3）
 *
 * main.c 的最终形态：HAL/时钟/UART/I2C/SPI init 之后调用 pill_app_run()。
 * pill_app_run 负责：各模块 init 装配 → 帧循环（HAL_GetTick 取时刻 →
 * pill_gravity_update → pill_fsm_step 返回周期 → 节拍等待）。
 * 除装配外不写业务逻辑：做什么由 fsm 决定，何时做由本模块决定。
 */
#ifndef APP_PILL_APP_H
#define APP_PILL_APP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief      应用主流程：装配全部模块并进入帧循环
 * @param      无
 * @return     无（不返回）
 * @note 实现已完成；main.c 已于 2026-10-15 接入（pill_app_run() 接管主循环，原演示循环
 *       休眠保留）。电源管理随 pill_config.h 的 PILL_POWER_EN 开关装配（当前 0 = 剔除）。
 */
void pill_app_run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_APP_H */
