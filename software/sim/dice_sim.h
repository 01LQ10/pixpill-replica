/**
 * @file      dice_sim.h
 * @brief     可移植骰子游戏核心头文件（2×2 点阵骰面，轻摇掷骰）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P11：与沙/液/蛇/方块/生命同级的骰子模式）
 * <tr><td>2026/10/17  <td>1.1.0     <td>PixPill  <td>骰面整改（用户定稿）：取消外框，点 = 2×2 像素、行列皆带 1 格间隔、
 *                                                    各面居中；新增 cell_map 压缩映射（修 18×6 直写导致的屏上错位）
 * <tr><td>2026/10/18  <td>1.2.0     <td>PixPill  <td>采用确认的 1–6 点阵图案，4/5 点位水平垂直对称
 * </table>
 */

/*
 * dice_sim.h — L1 可移植骰子核心（L1，与 snake_sim / tetris_sim 同级）
 *
 * 硬件约束决定的设计（2026-10-18 更新）：
 *   - 显示：无外框，按用户确认的 8×6 字符预览渲染；每个点块 = 2×2 像素，
 *     骰面居中于屏幕行 5..12、列 0..5；4/5 点位水平与垂直镜像对称；
 *   - 渲染：18×6 场景坐标经 cell_map 压缩成 cells[96]（2026-10-17 错位整改：
 *     cells[] 为过掩码压缩序，不能按行主序直写）；
 *   - 交互：进模式即显示一面（restart 后首帧用新熵选面）；轻摇 = 掷
 *     （约 roll_ms 快速翻面，每 face_ms 换一面且保证与上一面不同，时间到定格）；
 *     重摇 = 切模式由 pill_sim 层分流，本核心只提供 restart/roll。
 *   - 随机：16 位 LCG（1103515245/12345），首个 step 混入 now_ms 熵；
 *     换面步长 = 1 + rand%5（必不等于当前面，避免翻面循环出现规律同面）。
 *   - 与摇动手势正交：掷骰是对轻摇的响应，重摇两级阈值不受影响；
 *     骰子模式无倾角操纵。
 * 依赖边界：仅 <stdint.h>，时间由调用方注入（规则 R3，宿主可测）。
 */
#ifndef SIM_DICE_SIM_H
#define SIM_DICE_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dice_sim dice_sim_t; /**< 骰子对象（.c 内完整定义） */

/**
 * @brief  骰子参数表（0 字段 = 用内置默认）
 */
typedef struct
{
    uint32_t roll_ms;         /**< 掷骰翻面总时长 */
    uint32_t face_ms;         /**< 翻面时每面停留 */
    const uint16_t *cell_map; /**< 格索引 → cells 下标压缩映射（pill_cell_map()；
                               * NULL = 行主序直写，仅宿主调试用） */
} dice_config_t;

/**
 * @brief  骰子运行时信息
 */
typedef struct
{
    uint8_t face;    /**< 当前面值 1..6 */
    uint8_t rolling; /**< 1 = 翻面中；0 = 已定格 */
} dice_info_t;

/**
 * @brief        创建骰子对象
 * @param[in]    *cfg 参数表（NULL 或 0 字段 = 内置默认 roll 600ms / face 80ms）
 * @param[in]    seed 随机种子（首个 step 混入 now_ms 熵后才可预测）
 * @return       对象指针；内存不足返回 NULL（调用方负责 destroy）
 */
dice_sim_t *dice_sim_create(const dice_config_t *cfg, uint32_t seed);

/**
 * @brief        销毁骰子对象（NULL 安全）
 * @param[in]    *sim 指向对象
 * @return       无
 */
void dice_sim_destroy(dice_sim_t *sim);

/**
 * @brief        重置骰子（停翻面；首帧以新鲜熵重选一面——进模式语义）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 */
void dice_sim_restart(dice_sim_t *sim);

/**
 * @brief        掷骰（起翻面序列；时间基线取最近一次 step 的 now）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 的 pill_sim_app_action 在轻摇达标时调用；
 * 翻面中重复调用重新起序列（重掷）。
 */
void dice_sim_roll(dice_sim_t *sim);

/**
 * @brief        推进状态机（熵混入 / 换面 / 定格判定 / 重绘）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无
 */
void dice_sim_step(dice_sim_t *sim, uint32_t now_ms);

/**
 * @brief        读取显示缓冲（96 字节压缩序：点阵 63 其余 0）
 * @param[in]    *sim 指向对象
 * @return       缓冲指针；NULL 入参为 NULL
 * @note 骰面只占屏行 5..12，前 96 字节压缩下标即覆盖全部点阵
 */
const uint8_t *dice_sim_cells(const dice_sim_t *sim);

/**
 * @brief        读取运行时信息（面值/翻面态）
 * @param[in]    *sim 指向对象
 * @param[out]   *out 输出信息
 * @return       无
 */
void dice_sim_info(const dice_sim_t *sim, dice_info_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SIM_DICE_SIM_H */
