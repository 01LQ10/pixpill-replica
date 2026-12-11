/**
 * @file      life_sim.h
 * @brief     可移植生命游戏（Conway's Game of Life）核心头文件（18×6 胶囊场地）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/16  <td>1.0.0    <td>PixPill  <td>first upload（P10：与沙/液/蛇同级的第四种模拟模式）
 * </table>
 */

/*
 * life_sim.h — 可移植生命游戏核心（L1，与 liquid_sim / sand_sim / snake_sim 同级）
 *
 * 设计要点（2026-10-16 定稿，与用户确认）：
 *   - 全自动演化：无输入（生命模式不消费重力），step 只注入 now_ms 驱动代间隔；
 *   - 规则：康威 B3/S23，双缓冲推进，一代 = gen_ms（默认 500ms）；
 *   - 场地 = mask 有效格（000# 胶囊 18 行 × 6 列，圆角 12 格为墙）；
 *     边界 = 18×6 全环绕环面（行 0↔17、列 0↔5 回绕，与蛇的环绕先例一致），
 *     墙（无效格）永久记死：邻居查询落墙即死，绝不越界；
 *   - 播种：进入模式/重播时按 seed_density（默认 40%）随机铺满；
 *     LCG 随机（无硬件 TRNG），首个 step 混入 now_ms 熵（每次上电图案不同）；
 *   - 自动重播：种群清零（灭绝）立即换新种子；连续 stable_gens 代
 *     零出生零死亡（= 卡在静物）也换新种子；振荡器/滑翔机每代都在变，
 *     不会被误判打断；
 *   - 显示：活=63 灭=0（原汁原味，无年龄/残影层次）。
 *
 * 时间由调用方注入（规则 R3）；仅依赖 <stdint.h>，宿主 cc 可自测（example_host.c）。
 * 输出为 cells[]（有效格亮度，行主序过掩码压缩，与 ADR-A2 显示总线同序）。
 */
#ifndef PORTABLE_LIFE_SIM_H
#define PORTABLE_LIFE_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup life_sim_driver life sim driver
 * @brief life_sim 模块总组（可移植生命游戏）
 * @{
 */

/**
 * @brief  游戏配置结构体定义（创建时一次性传入；0 值字段回落内置默认）
 */
typedef struct {
    const uint8_t *mask;         /**< 指向 rows*cols 掩码（1=有效格），存活期内须有效 */
    uint8_t        rows;         /**< 场地行数（000# 胶囊 = 18） */
    uint8_t        cols;         /**< 场地列数（000# 胶囊 = 6） */
    uint16_t       gen_ms;       /**< 代间隔 ms（默认 500，半秒一代） */
    uint8_t        stable_gens;  /**< 连续 N 代零出生零死亡判停滞并自动重播（默认 10） */
    uint8_t        seed_density; /**< 播种密度 %（默认 40，96 格约 38 活细胞） */
} life_config_t;

/**
 * @brief  演化信息快照结构体定义（宿主自检/调试观测用）
 */
typedef struct {
    uint32_t generation;   /**< 累计代数（自动重播不归零） */
    uint16_t population;   /**< 当前活细胞数（0..有效格数） */
    uint16_t reseed_count; /**< 自动重播累计次数（自检断言用） */
} life_info_t;

/**
 * @brief  生命游戏对象的不透明句柄前向声明（实际定义在 life_sim.c）
 */
typedef struct life_sim life_sim_t;

/**
 * @defgroup life_sim_base_driver life sim base driver
 * @brief life_sim 公共 API 组
 * @{
 */

/**
 * @brief        创建生命游戏对象（建压缩映射表并随机播种）
 * @param[in]    *cfg 指向配置，不允许为 NULL（mask/rows/cols 必填，其余 0 回落默认）
 * @param[in]    seed LCG 种子（首个 step 会混入 now_ms 熵，宿主自测可传固定值）
 * @return       对象句柄
 *             - 非 NULL 创建成功
 *             - NULL 入参非法或内存不足（已释放全部半成品）
 */
life_sim_t *life_sim_create(const life_config_t *cfg, uint32_t seed);

/**
 * @brief        销毁对象并释放全部资源（允许 NULL）
 * @param[in]    *sim 指向对象，允许为 NULL
 * @return       无
 */
void life_sim_destroy(life_sim_t *sim);

/**
 * @brief        重播（按当前 LCG 状态换新随机种子；时间基线取最近一次 step 的 now）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 在"进入生命模式"时调用（进模式必播种）；灭绝/停滞自动重播也走此函数
 */
void life_sim_restart(life_sim_t *sim);

/**
 * @brief        推进演化（到点进一代并刷新渲染缓冲）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无（渲染结果经 life_sim_cells 消费）
 */
void life_sim_step(life_sim_t *sim, uint32_t now_ms);

/**
 * @brief        读取当前帧渲染缓冲（行主序过掩码压缩，与 ADR-A2 显示总线同序）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       指向 cell_count 字节亮度缓冲；入参非法返回 NULL
 */
const uint8_t *life_sim_cells(const life_sim_t *sim);

/**
 * @brief        读取演化信息快照（宿主自检/调试用）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[out]   *out 指向输出结构体，不允许为 NULL
 * @return       无
 */
void life_sim_info(const life_sim_t *sim, life_info_t *out);

/**
 * @brief        直接设置一格存活状态（宿主自检播种图案/调试用）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    r 行坐标
 * @param[in]    c 列坐标
 * @param[in]    alive 1=活 0=死
 * @return       无（越界或墙格忽略；会复位停滞计数并重算种群）
 */
void life_sim_set(life_sim_t *sim, uint8_t r, uint8_t c, uint8_t alive);

/**
 * @brief        读取一格存活状态（宿主自检/调试用）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    r 行坐标
 * @param[in]    c 列坐标
 * @return       1 活；0 死（含越界/墙格/入参非法）
 */
uint8_t life_sim_get(const life_sim_t *sim, uint8_t r, uint8_t c);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_LIFE_SIM_H */
