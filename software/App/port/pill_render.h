/**
 * @file      pill_render.h
 * @brief     显示适配层头文件（cells[96] → C8724 坐标与刷屏）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅接口）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>移除 Vofa HOST 后端（Middlewares/Vofa-Lib 整体删除），仅保留 HW 实屏
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>代码整理：map_test 声明裁剪（验证已完成，实现注释保留于 pill_render.c）
 * <tr><td>2026/10/19  <td>1.3.0    <td>PixPill  <td>亮度双通道：新增 pill_render_push_binary（二值映射 PILL_ON_PWM）
 * </table>
 */

/*
 * pill_render.h — L2 硬件适配层，系统唯一写屏出口（规则 R4 收口）
 *
 * 显示总线约定（ADR-A2）：全系统统一用 cells[96]（LED 索引序、每字节 0..63
 * 亮度等级）描述一帧画面；上屏分双通道（2026-10-19 亮度双通道）：
 *   - 分级（pill_render_push）：按 C8724 手册 gamma 表（PILL_PWM_MAX 缩放）换算，
 *     0..63 层次完整 —— 液体/蜡烛/充电动画呼吸；
 *   - 二值（pill_render_push_binary）：非 0 一律映射为 PILL_ON_PWM —— 沙/蛇/骰子/
 *     方块/生命/数字/开机·关机·ERR 动画，两个亮度宏互不干扰。
 * 沙（sand_sim_cells）、液（density 按 mask 压成 96）、动画（LED 索引序位图）
 * 三种输出格式归一后都经 pill_render_push / pill_render_push_binary 上屏。
 * 映射：cells[i] → (grid, segment)，网表已证 LED n(1基): grid=(n-1)%8+1、
 * seg=(n-1)/8+1；mask 行主序与物理 LED 序是否一致由 map_test 上机验证（A9）。
 * 后端（pill_config.h 开关 PILL_RENDER_HW_EN）：HW = C8724 实屏；依赖边界：
 * C8724 依赖仅存在于 .c；低功耗配对接口（sleep/wakeup、screen_off/on）透传
 * basic 示例对应函数。开关关闭时各接口为空操作恒 0。
 * （原 Vofa+ 上位机预览 HOST 后端已随 Middlewares/Vofa-Lib 整体移除，2026-10-09。）
 */
#ifndef APP_PILL_RENDER_H
#define APP_PILL_RENDER_H

#include <stdint.h>
#include "pill_brightness.h"
#include "pill_geometry.h" /* PILL_LED_COUNT（L1 几何唯一事实源） */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief      初始化显示适配层（按 pill_config.h 后端开关初始化各通道）
 * @param      无
 * @return     状态码
 *             - 0 成功
 *             - 1 失败（已启用的任一后端初始化失败）
 */
uint8_t pill_render_init(void);

/**
 * @brief        整帧上屏：批量写入内部帧缓冲并刷新
 * @param[in]    *cells 指向 96 字节亮度等级缓冲（LED 索引序，0..63），不允许为 NULL
 * @return       状态码
 *               - 0 成功
 *               - 1 失败（传空、亮度超界或已启用的任一后端发送失败）
 * @note 实屏通道由 PILL_RENDER_HW_EN 使能（P3 落地）
 */
uint8_t pill_render_push(const uint8_t cells[PILL_LED_COUNT]);

/**
 * @brief        整帧上屏（二值通道）：非 0 等级一律按 PILL_ON_PWM 输出，不经 gamma 曲线
 * @param[in]    *cells 指向 96 字节亮度等级缓冲（LED 索引序，0..63），不允许为 NULL
 * @return       状态码
 *               - 0 成功
 *               - 1 失败（传空、亮度超界或已启用的任一后端发送失败）
 * @note 沙/蛇/骰子/方块/生命/数字/开机·关机·ERR 动画等非亮即灭画面专用；
 *       亮度独立由 PILL_ON_PWM 控制（与分级通道 PILL_PWM_MAX 解耦，大块满亮不刺眼）
 */
uint8_t pill_render_push_binary(const uint8_t cells[PILL_LED_COUNT]);

/**
 * @brief      整屏填充同一亮度等级并立即显示（动画/测试用）
 * @param[in]  level 亮度等级，0..63
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_fill(uint8_t level);

/**
 * @brief      清屏（帧缓冲与屏幕同时清零）
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_clear(void);

/**
 * @brief      息屏（OE 关断，数据保留，不省电）
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_screen_off(void);

/**
 * @brief      息屏恢复（OE 打开）
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_screen_on(void);

/**
 * @brief      低功耗（清屏 → 休眠使能 → 休眠指令，典型 300 µA）
 * @return     状态码（0 成功，1 失败）
 * @note 进船运模式前调用；唤醒后画面需重新填充
 */
uint8_t pill_render_sleep(void);

/**
 * @brief      退出低功耗（唤醒指令 → 关闭休眠使能）
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_wakeup(void);

/* 原 pill_render_map_test 声明（2026-10-16 裁剪：A9 验证已完成 96/96，无调用者；
   实现恢复区见 pill_render.c） */
#if 0
/**
 * @brief      映射自检：行列扫描点亮，验证 mask 序 ↔ 物理 LED 序方向（P3 验收钩子）
 * @param      无
 * @return     状态码（0 成功，1 失败）
 */
uint8_t pill_render_map_test(void);
#endif /* #if 0（原 pill_render_map_test） */

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_RENDER_H */
