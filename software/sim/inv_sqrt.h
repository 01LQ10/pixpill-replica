/**
 * @file      inv_sqrt.h
 * @brief     可移植 1/sqrt(x) 近似计算头文件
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
 * inv_sqrt.h — 可移植的 1/sqrt(x) 近似
 *
 * 原实现（inv_sqrt_table.h/.cpp）用一张 512 项 float 查表
 * （index = dist_sq * 128，覆盖 dist_sq ∈ [0, 4.0]）来规避
 * Cortex-M0+ 无 FPU 时 sqrt 的昂贵开销，占用 2048 字节 Flash。
 *
 * 移植时这里提供两种等价实现，用宏选择：
 *   - 默认：Quake III 快速平方根倒数（纯整数位运算 + 2 次牛顿迭代），
 *           无查表、无 libm 依赖，约 1e-4 相对误差，跨平台一致。
 *   - INV_SQRT_USE_LIBM：严格使用 1.0f/sqrtf(x)（依赖 libm）。
 *
 * 若需与原固件逐位一致，可把原 inv_sqrt_table.cpp 的 512 项表
 * 原样迁入一个 .c 文件并按 INV_SQRT_TABLE_* 索引。
 */
#ifndef PORTABLE_INV_SQRT_H
#define PORTABLE_INV_SQRT_H

#ifdef __cplusplus
extern "C" {
#endif

#define INV_SQRT_TABLE_SIZE      512
#define INV_SQRT_TABLE_SCALE     128    // multiply dist_sq by this to get index

/**
 * @defgroup inv_sqrt_driver inv sqrt driver
 * @brief inv_sqrt 模块总组（1/sqrt(x) 近似计算）
 * @{
 */

/**
 * @defgroup inv_sqrt_base_driver inv sqrt base driver
 * @brief inv_sqrt 公共 API 组
 * @{
 */

/**
 * @brief      计算 1/sqrt(x) 的近似值
 * @param[in]  x 被开平方的浮点数
 * @return     1/sqrt(x) 的近似值
 *             - 0.0f 当 x <= 0 时（仅 INV_SQRT_USE_LIBM 实现保证该行为）
 *             - 其它值 1/sqrt(x) 的近似值
 * @note       默认的 Quake III 实现假定 x > 0，调用方需自行保证；
 *             液体碰撞检测仅在 dist_sq >= 0.001f 时才调用本函数
 */
float inv_sqrt(float x);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_INV_SQRT_H */
