/**
 * @file      pill_geometry.h
 * @brief     胶囊（PixPill）显示几何/拓扑数据模块头文件
 * @version   1.1.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>按 LibDriver 编程范式补齐 Doxygen 注释
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>新增 pill_cell_map()：18×6 格索引 → 96 字节压缩下标共享映射
 *                                                   （骰子/方块渲染错位整改；懒构建一次，无堆分配）
 * </table>
 */

/*
 * pill_geometry.h — 胶囊（PixPill）显示几何/拓扑数据模块
 *
 * 把原 liquidsim.h 里的 LIQUID_LED_MASK / LIQUID_LED_ROW / LIQUID_LED_COL，
 * 以及 pixpill_neighbors_table.h 里的 LED_NEIGHBORS / SCAN_ORDER_GRAVITY_*，
 * 集中为“硬件形状”数据源。
 *
 * 关键点：neighbors 表与 6 张扫描序并不是独立数据，它们可由
 *   row/col（LED 索引 → 行列） + mask（行列 → 是否有效）唯一派生。
 * 本模块用 row/col + mask 作为“最小事实”，运行时派生其余表，
 * 结果与原固件的手写表逐项一致（见 .c 中推导规则注释）。
 *
 * 移植到其它形状的显示时，只需替换 row/col/mask/boundary 即可。
 */
#ifndef PORTABLE_PILL_GEOMETRY_H
#define PORTABLE_PILL_GEOMETRY_H

#include "liquid_sim.h"
#include "sand_sim.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup pill_geometry_driver pill geometry driver
 * @brief pill_geometry 模块总组（胶囊显示几何与拓扑数据）
 * @{
 */

/**
 * @brief  胶囊几何维度宏定义（000# 胶囊 18 行 × 6 列）
 */
#define PILL_ROWS       18                /**< 网格行数 */
#define PILL_COLS       6                 /**< 网格列数 */
#define PILL_LED_COUNT  96                /**< 有效 LED 单元数 = 18×6 掩码内 1 的个数 */
#define PILL_CELL_INVALID 0xFFFFu         /**< cell_map 中无效格（墙）标记 */

/**
 * @defgroup pill_geometry_base_driver pill geometry base driver
 * @brief pill_geometry 公共 API 组
 * @{
 */

/**
 * @brief      获取胶囊液体几何描述（mask + 边界回调）
 * @param      无
 * @return     指向几何结构体的指针（静态常量，非 NULL）
 *             - 非 NULL 几何描述地址
 * @note       液体几何为静态常量，勿修改；其内部 mask 与回调长期有效
 */
const liquid_geometry_t *pill_liquid_geometry(void);

/**
 * @brief      获取共享压缩映射表（18×6 格索引 → cells[96] 压缩下标）
 * @param      无
 * @return     指向 rows*cols 项 uint16 映射表（静态，非 NULL）
 *             - 有效格 = 压缩 LED 下标 0..95；墙 = PILL_CELL_INVALID
 * @note 首次调用从 mask 懒构建（此后常驻，无堆分配）；供骰子/方块等
 *       按格渲染的引擎把 18×6 场景坐标写进 96 字节显示缓冲（2026-10-17
 *       渲染错位整改：cells[] 是过掩码压缩序，不能按行主序直写）
 */
const uint16_t *pill_cell_map(void);

/**
 * @brief        派生并构建落沙元胞拓扑（邻接表 + 6 张扫描序）
 * @param        无
 * @return       拓扑结构体指针
 *               - 非 NULL 构建成功
 *               - NULL 构建失败（内存不足）
 * @note         动态分配，用毕须调用 pill_sand_topology_free 释放；
 *               数据由 row/col + mask 唯一派生，与原固件手写表逐项一致
 */
sand_topology_t *pill_sand_topology_build(void);

/**
 * @brief      释放 pill_sand_topology_build 构建的拓扑
 * @param[in]  *topo 指向拓扑结构体，允许为 NULL（此时直接返回）
 * @return     无
 * @note       会一并释放 neighbors 与 6 张扫描序数组
 */
void             pill_sand_topology_free(sand_topology_t *topo);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_PILL_GEOMETRY_H */
