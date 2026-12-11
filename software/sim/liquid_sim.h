/**
 * @file      liquid_sim.h
 * @brief     可移植液体（SPH-like）粒子模拟核心头文件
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
 * liquid_sim.h — 可移植液体（SPH-like）粒子模拟核心
 *
 * 从原 Liquidsim.cpp / liquidsim.h 提取、抽象后得到的纯算法层：
 *   - 去掉 `#include "main.h"` / BMA530 / IS31FL3736 等硬件依赖；
 *   - 重力向量由外部按“网格坐标系”注入（gx 向右为正，gy 向下为正）；
 *   - LED 布局（行/列/掩码/胶囊边界）由 geometry 数据 + 回调提供；
 *   - 输出为密度场（rows*cols 个 float），由适配层映射到实际显示。
 *
 * 移植时只需要实现一个硬件适配层（读加速度 + 写显示），核心无需改动。
 */
#ifndef PORTABLE_LIQUID_SIM_H
#define PORTABLE_LIQUID_SIM_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup liquid_sim_driver liquid sim driver
 * @brief liquid_sim 模块总组（可移植液体粒子模拟）
 * @{
 */

/**
 * @brief  可调参数结构体定义（原 liquidsim.h 中的 #define，集中为一处便于调参）
 * @note   字段行尾注释给出对应的原始宏与默认值，修改后须与固件侧保持一致
 */
typedef struct {
    uint8_t  substeps;                    /**< 每帧子步数（原 SUBSTEPS = 2） */
    float    damping;                     /**< 速度阻尼系数（原 LIQUID_DAMPING = 0.88f） */
    float    gravity_scale;               /**< 重力缩放系数（原 LIQUID_GRAVITY_SCALE = 1.4f） */
    float    dt;                          /**< 每帧时间步长（原 LIQUID_DT = 1.0f） */
    float    min_dist;                    /**< 粒子间最小间距（原 LIQUID_MIN_DIST = 1.24f） */
    float    collision_damping;           /**< 碰撞速度交换的阻尼（原 LIQUID_COLLISION_DAMPING = 0.5f） */
    uint8_t  collision_iters;             /**< 碰撞迭代次数（原 LIQUID_COLLISIONS_ITERS = 1） */
    float    attract_strength;            /**< 表面张力强度，0 = 关闭（原 LIQUID_ATTRACT_STRENGTH = 0.0f） */
    float    attract_radius;              /**< 表面张力作用半径（原 LIQUID_ATTRACT_RADIUS = 1.80f） */
    float    wall_push_margin;            /**< 容器壁推回的边距（原 WALL_PUSH_MARGIN = 0.3f） */
    float    wall_push_strength;          /**< 容器壁推回的强度（原 WALL_PUSH_STRENGTH = 1.4f） */
    float    density_max_brightness;      /**< 密度归一化上限（原 DENSITY_MAX_BRIGHTNESS = 255.0f） */
    float    density_per_particle;        /**< 单粒子贡献的密度值（原 DENSITY_PER_PARTICLE = 307.0f） */
    float    density_pressure_threshold;  /**< 密度压力阈值（原 LIQUID_DENSITY_PRESSURE_THRESHOLD = 95.0f） */
    float    pressure_strength;           /**< 密度压力强度，0 = 关闭（原 LIQUID_PRESSURE_STRENGTH = 3.6f） */
} liquid_params_t;

/**
 * @brief  几何描述结构体定义（替代原 LIQUID_LED_MASK / _get_boundary）
 */
typedef struct {
    uint8_t rows;      /**< 网格行数 = 18 */
    uint8_t cols;      /**< 网格列数 = 6  */
    const uint8_t *mask; /**< 指向 rows*cols 掩码，1 = 有效 LED 单元（原 LIQUID_LED_MASK） */

    /*
     * 容器边界回调：给定 y（0..rows-1），返回该高度允许的 x 范围 [left,right]。
     * 原 `_get_boundary()` 的胶囊形状（顶部/底部收口）由此注入。
     * 为 NULL 时退化为矩形边界 [0, cols-1]。
     * mask 与回调在对象存活期内必须保持有效。
     */
    void (*get_boundary)(float y, float *left, float *right);   /**< 指向 get_boundary() 函数地址；为 NULL 时退化为矩形边界 */
} liquid_geometry_t;

/**
 * @brief  模拟配置结构体定义（创建液体对象时一次性传入）
 */
typedef struct {
    const liquid_params_t   *params;      /**< 指向参数表，不允许为 NULL */
    const liquid_geometry_t *geom;        /**< 指向几何描述，不允许为 NULL，其 mask 须保持有效 */
    uint8_t                 particle_num; /**< 粒子数（固件默认 16） */
} liquid_config_t;

/**
 * @brief  液体模拟对象的不透明句柄前向声明（实际定义在 liquid_sim.c）
 */
typedef struct liquid_sim liquid_sim_t;

/**
 * @defgroup liquid_sim_base_driver liquid sim base driver
 * @brief liquid_sim 公共 API 组
 * @{
 */

/**
 * @brief      获取与固件一致的默认参数表
 * @param      无
 * @return     指向默认参数结构体的指针（静态常量，非 NULL）
 *             - 非 NULL 默认参数表地址
 * @note       调用方不得修改该结构体内容
 */
const liquid_params_t *liquid_params_default(void);

/**
 * @brief        创建液体模拟对象
 * @param[in]    *cfg 指向液体配置结构体（内部按值拷贝，但 params/geom 指向的数据须保持有效）
 * @return       液体对象指针
 *               - 非 NULL 创建成功
 *               - NULL 创建失败（cfg/params/geom/mask 为 NULL 或内存不足）
 * @note         对象使用完毕须调用 liquid_sim_destroy 释放
 */
liquid_sim_t *liquid_sim_create(const liquid_config_t *cfg);

/**
 * @brief      销毁液体模拟对象并释放其占用的内存
 * @param[in]  *sim 指向液体对象，允许为 NULL（此时直接返回）
 * @return     无
 * @note       不会释放 params/geom 中的数据，它们由调用方自行管理
 */
void liquid_sim_destroy(liquid_sim_t *sim);

/**
 * @brief        推进一帧液体模拟
 * @param[in]    *sim 指向液体对象
 * @param[in]    gx 已映射到网格坐标系的重力 x 分量（含 gravity_scale，向右为正）
 * @param[in]    gy 已映射到网格坐标系的重力 y 分量（含 gravity_scale，向下为正）
 * @return       无
 * @note         适配层通常这样算（BMA530 背装、2G 量程、±0.03g 死区）：
 *               ax = raw_ax / 16384.0f;  if (|ax| < 0.03f) ax = 0;
 *               ay = raw_ay / 16384.0f;  if (|ay| < 0.03f) ay = 0;
 *               gx = -ay * gravity_scale;
 *               gy =  ax * gravity_scale;
 */
void liquid_sim_step(liquid_sim_t *sim, float gx, float gy);

/**
 * @brief        读取当前密度场
 * @param[in]    *sim 指向液体对象
 * @param[out]   *out 指向接收缓冲，至少 rows*cols 个 float
 * @return       无
 * @note         数值范围约 [0, 255]，夹取与映射到 LED 亮度由适配层负责；
 *               入参为 NULL 时直接返回
 */
void liquid_sim_get_density(const liquid_sim_t *sim, float *out);

/**
 * @brief        读取粒子数
 * @param[in]    *sim 指向液体对象
 * @return       粒子数
 *               - 0 当入参为 NULL 时
 *               - 其它值 粒子总数
 * @note         none
 */
uint8_t liquid_sim_particle_count(const liquid_sim_t *sim);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_LIQUID_SIM_H */
