/**
 * @file      sand_sim.h
 * @brief     可移植“落沙”元胞自动机核心头文件
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>按 LibDriver 编程范式补齐 Doxygen 注释
 * </table>
 */

/*
 * sand_sim.h — 可移植“落沙”元胞自动机核心
 *
 * 从原 Sandsim.cpp / sandsim.h / pixpill_neighbors_table.h 提取、抽象：
 *   - 元胞拓扑（96 个 LED 单元的 8 邻接表 + 6 种扫描顺序）由数据注入，
 *     不再硬编码依赖胶囊形状；
 *   - 重力方向（g_row/g_col，正值 = 向下/向右）由适配层注入；
 *   - 输出为元胞占用数组（每单元 uint8_t，0=空，1=沙，速度 1..5），
 *     由适配层映射到显示。
 *
 * 移植其它形状的显示时，只需提供一套新的 sand_topology_t 数据表。
 */
#ifndef PORTABLE_SAND_SIM_H
#define PORTABLE_SAND_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup sand_sim_driver sand sim driver
 * @brief sand_sim 模块总组（可移植落沙元胞自动机）
 * @{
 */

/**
 * @brief  8 方向邻域索引宏定义（顺时针，与原 pixpill_neighbors_table.h 一致）
 * @note   该顺序即 sand_topology_t.neighbors 数组的第二维下标
 */
#define NEIGHBOR_UP         0u   /**< 上 */
#define NEIGHBOR_UP_RIGHT   1u   /**< 右上 */
#define NEIGHBOR_RIGHT      2u   /**< 右 */
#define NEIGHBOR_DOWN_RIGHT 3u   /**< 右下 */
#define NEIGHBOR_DOWN       4u   /**< 下 */
#define NEIGHBOR_DOWN_LEFT  5u   /**< 左下 */
#define NEIGHBOR_LEFT       6u   /**< 左 */
#define NEIGHBOR_UP_LEFT    7u   /**< 左上 */

/**
 * @brief  扫描顺序索引枚举定义（与原 SCAN_ORDER_GRAVITY_* 对应）
 */
enum {
    SCAN_DOWN       = 0,         /**< 重力以“下”为主时的扫描序（row 降序） */
    SCAN_RIGHT      = 1,         /**< 重力以“右”为主时的扫描序（col 升序） */
    SCAN_DOWN_RIGHT = 2,         /**< 重力指向右下时的扫描序 */
    SCAN_DOWN_LEFT  = 3,         /**< 重力指向左下时的扫描序 */
    SCAN_UP_RIGHT   = 4,         /**< 重力指向右上时的扫描序 */
    SCAN_UP_LEFT    = 5,         /**< 重力指向左上时的扫描序 */
    SCAN_COUNT      = 6          /**< 扫描序总数（仅作数组上界，非有效索引） */
};

/**
 * @brief  落沙元胞拓扑描述结构体（由适配层注入，核心不关心具体硬件形状）
 * @note   所有指针指向的数据须在拓扑对象及其使用者（sand_sim 对象）存活期内保持有效
 */
typedef struct {
    uint8_t      cell_count;          /**< 元胞数（胶囊为 96） */
    const int8_t *neighbors;          /**< 指向 [cell_count * 8] 邻接表，-1 = 无邻居（墙） */
    const uint8_t *scan[SCAN_COUNT];  /**< 指向各方向扫描顺序数组，每个 cell_count 项 */
} sand_topology_t;

/**
 * @brief  落沙模拟对象的不透明句柄前向声明（实际定义在 sand_sim.c）
 */
typedef struct sand_sim sand_sim_t;

/**
 * @defgroup sand_sim_base_driver sand sim base driver
 * @brief sand_sim 公共 API 组
 * @{
 */

/**
 * @brief        创建落沙模拟对象
 * @param[in]    *topo 指向元胞拓扑结构体（内部按值拷贝，但其指针成员须保持有效）
 * @param[in]    sand_num 初始撒沙的元胞数
 * @return       落沙对象指针
 *               - 非 NULL 创建成功
 *               - NULL 创建失败（topo 为 NULL、neighbors 为 NULL、cell_count 为 0 或内存不足）
 * @note         对象使用完毕须调用 sand_sim_destroy 释放
 */
sand_sim_t *sand_sim_create(const sand_topology_t *topo, uint8_t sand_num);

/**
 * @brief      销毁落沙模拟对象并释放其占用的内存
 * @param[in]  *sim 指向落沙对象，允许为 NULL（此时直接返回）
 * @return     无
 * @note       不会释放 topo 中的数据，topo 由调用方自行管理
 */
void sand_sim_destroy(sand_sim_t *sim);

/**
 * @brief        推进一帧落沙模拟
 * @param[in]    *sim 指向落沙对象
 * @param[in]    g_row 重力的行分量（正值 = 向下）
 * @param[in]    g_col 重力的列分量（正值 = 向右）
 * @return       无
 * @note         数值即加速度计原始 LSB（如 BMA530 2G 量程下 ±16384 附近）；
 *               适配层负责把传感器轴映射到屏幕行列方向
 */
void sand_sim_step(sand_sim_t *sim, int16_t g_row, int16_t g_col);

/**
 * @brief        读取元胞占用数组
 * @param[in]    *sim 指向落沙对象
 * @return       指向 cell_count 个 uint8_t 的数组首地址
 *               - 非 NULL 有效指针
 *               - NULL 入参非法
 * @note         0 = 空，1 = 静止沙，2..5 = 下落速度；有效期至下一次 sand_sim_step
 */
const uint8_t *sand_sim_cells(const sand_sim_t *sim);

/**
 * @brief        读取元胞总数
 * @param[in]    *sim 指向落沙对象
 * @return       元胞数
 *               - 0 当入参为 NULL 时
 *               - 其它值 元胞总数
 * @note         none
 */
uint8_t sand_sim_cell_count(const sand_sim_t *sim);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_SAND_SIM_H */
