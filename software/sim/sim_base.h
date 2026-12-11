/**
 * @file      sim_base.h
 * @brief     通用类型与状态码头文件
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
 * sim_base.h — 通用类型与状态码（C 版，替代原 sim_base.h 中的 class SimBase）
 *
 * 原实现用抽象基类 + 虚函数实现多态：
 *     class SimBase { virtual Status init()/calc()/draw() = 0; ... };
 *
 * C 版本用“不透明句柄 + 结构体 + 函数”表达，避免虚表与 RTTI，
 * 对 Cortex-M0+ 等无 C++ 运行时的小资源目标更友好。
 */
#ifndef PORTABLE_SIM_BASE_H
#define PORTABLE_SIM_BASE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup sim_base_driver sim base driver
 * @brief sim_base 模块总组（通用类型与状态码）
 * @{
 */

/**
 * @brief  状态码枚举定义（原 C++ 的 SimBase::Status）
 * @note   与原枚举逐值对应，数值不可更改，否则会破坏上层判断
 */
typedef enum {
    SIM_OK        = 0,   /**< 状态正常（Status::OK） */
    SIM_ERR_ACCEL = 1,   /**< 加速度计读取/初始化失败（Status::ERR_ACCEL） */
    SIM_ERR_LED   = 2,   /**< LED 写入失败（Status::ERR_LED） */
    SIM_ERR       = 3    /**< 通用错误（Status::ERR） */
} sim_status_t;

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_SIM_BASE_H */
