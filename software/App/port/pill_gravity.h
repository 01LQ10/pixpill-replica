/**
 * @file      pill_gravity.h
 * @brief     重力向量适配层头文件（SC7A20H → 网格坐标系）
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
 * pill_gravity.h — L2 硬件适配层，系统唯一 IMU 出口（规则 R4 收口）
 *
 * 职责：每帧读一次 SC7A20H，输出网格坐标系重力观测 pill_gravity_t：
 *   - gx/gy：单位 g、死区（±0.03g）已应用 —— 供液体模拟与静止判定；
 *   - sx/sy：gx/gy × 16384 的 BMA530 2G 等效整数 —— 供沙 8 扇区、
 *     摇晃/静止阈值直接复用原版数值语义（ADR-A6）。
 * 依赖边界：头文件只依赖 <stdint.h>；SC7A20H 依赖仅存在于 .c（R5/R4）。
 * 轴向/符号/背对背取反 = 本模块 .c 内唯一配置点，P2 实测定向后固化。
 */
#ifndef APP_PILL_GRAVITY_H
#define APP_PILL_GRAVITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  一帧重力观测结构体定义（网格坐标系：x 向右为正，y 向下为正）
 */
typedef struct
{
    float   gx; /**< 单位 g，死区已应用（液体模拟 / 静止判定用） */
    float   gy; /**< 单位 g，死区已应用（液体模拟 / 静止判定用） */
    int16_t sx; /**< gx×16384 等效 LSB（沙 8 扇区 / 摇晃阈值用） */
    int16_t sy; /**< gy×16384 等效 LSB（沙 8 扇区 / 摇晃阈值用） */
} pill_gravity_t;

/**
 * @brief      初始化加速度计（封装 sc7a20h_basic_init，量程 ±2G）
 * @param      无
 * @return     状态码
 *             - 0 成功
 *             - 1 失败（I2C 无应答或初始化被拒）
 */
uint8_t pill_gravity_init(void);

/**
 * @brief        读取一帧重力观测并完成轴映射/死区/等效换算
 * @param[out]   *g 指向输出结构体，不允许为 NULL
 * @return       状态码
 *               - 0 成功
 *               - 1 读取失败或入参非法（调用方沿用上一次的值）
 *               - 2 无新样本（总线健康但 ODR 周期未到，沿用上一次的值，
 *                   不得计入读失败；数据引擎冻死由调用方陈旧判定兜底）
 * @note 读取失败时调用方保持上一次的值即可
 */
uint8_t pill_gravity_update(pill_gravity_t *g);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_GRAVITY_H */
