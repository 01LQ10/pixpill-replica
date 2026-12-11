/**
 * @file      pill_sim.h
 * @brief     模拟引擎封装头文件（沙/液/蛇/骰子/方块/生命/蜡烛七引擎 + 模式管理）
 * @version   1.8.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅接口）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>新增 PILL_MODE_SNAKE（P9）：三模式循环 + 死亡摇动重开分流
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>新增 PILL_MODE_LIFE（P10）：四模式循环；进蛇/进生命均开新局
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>手势分工整改：新增 pill_sim_app_action（轻摇分发）；重摇永远切模式（删死亡拦截）；生命帧 20ms
 * <tr><td>2026/10/17  <td>1.4.0    <td>PixPill  <td>P11/P12：新增 PILL_MODE_DICE / PILL_MODE_TETRIS 六模式循环；轻摇分发骰子掷骰/方块开局
 * <tr><td>2026/10/17  <td>1.5.0    <td>PixPill  <td>内存整改（用户定稿）：六引擎常驻改单模式驻留——init 只建默认模式，toggle 先销毁旧模式再创建新模式；堆峰值 ~4.9KB→~1.7KB
 * <tr><td>2026/10/18  <td>1.6.0    <td>PixPill  <td>P13 落地：新增 PILL_MODE_CANDLE（蜡烛，Fire2012 热场）插液↔蛇间，七模式循环；轻摇分发吹熄/复燃
 * <tr><td>2026/10/19  <td>1.7.0    <td>PixPill  <td>亮度双通道：新增 pill_sim_mode_is_graded（分级模式 = 液/蜡烛，供 fsm 分流上屏通道）
 * <tr><td>2026/10/19  <td>1.8.0    <td>PixPill  <td>循环顺序调整（用户定稿）：方块↔骰子互换 → 沙→液→蜡烛→蛇→方块→骰子→生命→沙；
 *                                                   新增 pill_sim_set_mode（开机恢复存档模式）+ PILL_MODE_COUNT 哨兵
 * </table>
 */

/*
 * pill_sim.h — L3 纯逻辑：L1 算法核心（liquid_sim / sand_sim / snake_sim / dice_sim /
 * tetris_sim / life_sim / candle_sim / pill_geometry）的唯一使用者，对上层隐藏多引擎细节。
 * 资源策略（2026-10-17 内存整改，取代原 ADR-A5“引擎常驻”）：单模式驻留 ——
 * init 只创建默认模式引擎，切换 = 销毁旧模式资源 → 创建新模式资源。
 *
 * 输出统一为 cells[96]（ADR-A2 显示总线）：
 *   - 液体：density[18×6] 保持物理量 0..255，按 mask 行主序量化为 0..63 亮度等级；
 *   - 沙：  sand_sim_cells() 的占用/速度值映射为亮度；
 *   - 蛇：  snake_sim_cells() 已按同一压缩序输出 0/63，直接拷贝；
 *   - 骰子：dice_sim_cells() 同上（骰面 63 空格 0）；
 *   - 方块：tetris_sim_cells() 同上（锁定 63 / 活动块 48 / 分数 63）；
 *   - 生命：life_sim_cells() 同上（活=63 灭=0）；
 *   - 蜡烛：热量线性量化为 0..63，硬件 gamma 表负责输出曲线。
 * 帧节拍策略由 pill_sim_next_period_ms() 给出（原版：液体 0=尽力而为，
 * 沙按倾角自适应 20..200ms；蛇/骰子/方块/生命 = 20ms 输入采样帧，保证摇动检测
 * 分辨率——检测器每主循环只喂一次；游戏节拍（tick/代/重力）在 L1 内按 now_ms 自计时）。
 * 手势分工（2026-10-16 整改，2026-10-17 扩展）：重摇（8 翻转）→ pill_sim_toggle_mode
 * 永远切模式；轻摇（半程 4 翻转）→ pill_sim_app_action 应用内操作
 * （蛇开局/重开、生命重播、骰子掷骰、方块开局/重开）。
 * 依赖边界：.c 只依赖 L1 与 pill_gravity_t 类型，禁止 include 任何
 * HAL/BSP（规则 R3，宿主 cc 可自测）。
 */
#ifndef APP_PILL_SIM_H
#define APP_PILL_SIM_H

#include <stdint.h>
#include "pill_brightness.h"
#include "pill_gravity.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  模式枚举定义
 */
typedef enum
{
    PILL_MODE_LIQUID  = 0, /**< 液体模式（原版默认） */
    PILL_MODE_SAND    = 1, /**< 沙模式 */
    PILL_MODE_SNAKE   = 2, /**< 贪吃蛇模式（P9，倾角操纵） */
    PILL_MODE_DICE    = 3, /**< 骰子模式（P11，轻摇掷骰） */
    PILL_MODE_TETRIS  = 4, /**< 俄罗斯方块模式（P12，倾角操纵 + 轻摇旋转） */
    PILL_MODE_LIFE    = 5, /**< 生命游戏模式（P10，全自动演化） */
    PILL_MODE_CANDLE  = 6, /**< 蜡烛模式（P13，Fire2012 热场；轻摇吹熄↔复燃） */
    PILL_MODE_COUNT   = 7  /**< 模式总数哨兵（边界校验/存档判无效用，非有效模式） */
} pill_mode_t;

/**
 * @brief      初始化模拟引擎（仅创建默认模式引擎，其余模式切到时按需创建）
 * @param      无
 * @return     状态码（0 成功，1 失败；幂等，重复调用先销毁七模式全部旧资源）
 * @note 2026-10-17 内存整改：单模式驻留，堆峰值 = 单模式最大占用（沙 ~1.7KB）
 */
uint8_t pill_sim_init(void);

/**
 * @brief      查询当前模式
 * @param      无
 * @return     当前模式（未 init 时为 PILL_MODE_LIQUID）
 */
pill_mode_t pill_sim_mode(void);

/**
 * @brief      切换模拟模式（重摇达标时由 fsm 调用；任何模式、任何相位一律切模式）
 * @param      无
 * @return     无（先销毁旧模式资源再创建新模式；创建失败仅打日志不停机，
 *             引擎 NULL 时 step 冻结上帧画面，可再摇走）
 * @note 七模式循环 沙→液→蜡烛→蛇→方块→骰子→生命→沙（2026-10-19 方块↔骰子互换定稿），
 * 单模式驻留（2026-10-17 内存整改）；
 * 四个开新局语义由 create 天然满足：
 * 进蛇 → STANDBY 待机屏（不自动开局）、进骰子 → 首帧新鲜熵选一面、
 * 进方块 → STANDBY 待机屏（不自动开局）、进生命 → 播新种。
 * 蛇死亡/分数/待机态的摇动拦截已删除（2026-10-16 手势分工整改）：重摇永远切模式，
 * 死局/待机的重开改走轻摇 pill_sim_app_action → snake_sim_start（方块/骰子同理）。
 */
void pill_sim_toggle_mode(void);

/**
 * @brief      轻摇应用内操作分发（轻摇达标时由 fsm 调用）
 * @param      无
 * @return     无
 * @note 蛇：STANDBY/DEAD/SCORE/IDLE → snake_sim_start（重开直达 READY），
 * READY/RUNNING 忽略（防误触丢局）；
 * 骰子：dice_sim_roll（掷骰，翻面中重复触发 = 重掷）；
 * 方块：TETRIS_STATE_STANDBY/SCORE/IDLE → tetris_sim_start（重开直达 READY），
 * READY/RUNNING/FLASH 忽略（防误触丢局）；
 * 生命：life_sim_restart（手动播新种）；蜡烛：candle_sim_app（吹熄↔复燃）；沙/液：无操作
 */
void pill_sim_app_action(void);

/**
 * @brief        按当前模式推进一帧并刷新内部帧
 * @param[in]    *g 指向本帧重力观测，不允许为 NULL
 * @param[in]    now_ms 当前毫秒时刻（时间注入，R3）
 * @return       状态码（0 成功，1 失败；未 init 或入参非法）
 * @note 液体 gravity_scale(1.4)/死区换算在本函数内完成；沙以 sx/sy 判 8 扇区；
 * 蛇注入 now_ms 驱动内部状态机（tick/阶段计时全在 snake_sim 内）
 */
uint8_t pill_sim_step(const pill_gravity_t *g, uint32_t now_ms);

/**
 * @brief      查询下一帧建议周期
 * @param      无
 * @return     毫秒；液体 0（不等待），沙为 PILL_SAND_DELAY_MS(tilt)，
 *             蛇/生命为 PILL_SNAKE_FRAME_MS / PILL_LIFE_FRAME_MS（20ms 输入采样帧；
 *             蛇 tick、生命代间隔均在 L1 内按 now_ms 自计时，不随采样帧变化）
 */
uint32_t pill_sim_next_period_ms(void);

/**
 * @brief      读取当前帧显示缓冲（ADR-A2 显示总线）
 * @param      无
 * @return     指向 96 字节亮度缓冲
 *             - 非 NULL 有效缓冲（有效期待到下一次 pill_sim_step）
 *             - NULL 引擎未初始化
 */
const uint8_t *pill_sim_cells(void);

/**
 * @brief      查询当前模式是否分级画面（0..63 层次输出）
 * @param      无
 * @return     1 分级（液体/蜡烛，输出走 pill_render_push gamma 通道）；
 *             0 二值非亮即灭（沙/蛇/骰子/方块/生命/数字，走 pill_render_push_binary）
 * @note 供 fsm 在唯一混合调用点（sim 帧上屏）分流双通道；模式切换即刻生效
 */
uint8_t pill_sim_mode_is_graded(void);

/**
 * @brief      直接切到指定模式（开机恢复关机存档模式用，2026-10-19 新增）
 * @param[in]  mode 目标模式（PILL_MODE_COUNT 及以上判非法）
 * @return     0 成功（含目标 == 当前模式的空操作）；1 参数非法
 * @note 需在 pill_sim_init 之后调用；资源策略与 toggle 相同（先销毁旧模式
 * 资源再创建新模式，单模式驻留）；创建失败仅打日志不停机。
 */
uint8_t pill_sim_set_mode(pill_mode_t mode);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_SIM_H */
