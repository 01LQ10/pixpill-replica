/**
 * @file      pill_gamma.h
 * @brief     C8724 64 级 gamma 亮度转换接口
 */
#ifndef APP_PILL_GAMMA_H
#define APP_PILL_GAMMA_H

#include <stdint.h>
#include "pill_brightness.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief      将 0..63 应用亮度等级转换为 C8724 的 8-bit PWM
 * @param[in]  level 应用亮度等级
 * @param[out] pwm 转换后的原始 PWM，不允许为 NULL
 * @return     0 成功；1 参数非法（等级超界或输出指针为空）
 * @note 输出 = datasheet §16 原值 × PILL_PWM_MAX / 255（比例限幅，四舍五入；
 *       上限与曲线缩放见 pill_config.h / pill_gamma.c v1.1.0）
 */
uint8_t pill_gamma_to_pwm(uint8_t level, uint8_t *pwm);

/**
 * @brief      非亮即灭（二值）映射：非 0 等级 → PILL_ON_PWM，0 → 0
 * @param[in]  level 应用亮度等级（任意 0..63，非 0 即视为“亮”）
 * @param[out] pwm 转换后的原始 PWM，不允许为 NULL
 * @return     0 成功；1 参数非法（输出指针为空）
 * @note 不走 gamma 曲线：二值画面（沙/蛇/骰子/方块/生命/数字/开机·关机·ERR 动画）
 *       亮度由 pill_config.h 的 PILL_ON_PWM 单独控制，与分级通道（PILL_PWM_MAX）解耦
 */
uint8_t pill_gamma_binary_to_pwm(uint8_t level, uint8_t *pwm);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_GAMMA_H */
