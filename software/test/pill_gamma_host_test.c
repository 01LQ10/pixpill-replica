/**
 * @file      pill_gamma_host_test.c
 * @brief     C8724 64 级 gamma 表宿主回归测试（datasheet 真值 + PILL_PWM_MAX 限幅）
 *
 * 编译（仓库根目录）：
 *     cc -std=c99 -Wall -Wextra test/pill_gamma_host_test.c App/port/pill_gamma.c \
 *        -I App/port -I sim -I App/sys -o test/pill_gamma_host_test
 *
 * 断言（2026-10-18 亮度限幅整改后；2026-10-19 补二值通道）：
 *   1) 输出 = datasheet §16 原值 × PILL_PWM_MAX / 255（四舍五入，比例缩放非截断）；
 *   2) 非严格单调不减（缩放取整在低段允许平档，如 level 2/3 同为 2）；
 *   3) 顶点恒 = PILL_PWM_MAX（分级模式最大亮度上限生效）；
 *   4) 超界等级 / 空指针参数被拒；
 *   5) 二值映射（pill_gamma_binary_to_pwm）：0 → 0，非 0 → PILL_ON_PWM，空指针被拒。
 */
#include <stdint.h>
#include <stdio.h>

#include "pill_gamma.h"
#include "pill_config.h"

/* datasheet §16 原始真值（BSP/C8724/datasheet/md-C8724QP.md §16，C0..C63 对应 PWM）。 */
static const uint8_t s_datasheet_pwm[PILL_BRIGHTNESS_LEVELS] = {
      0u,   1u,   2u,   3u,   4u,   5u,   6u,   7u,
      8u,  10u,  12u,  14u,  16u,  18u,  20u,  22u,
     24u,  26u,  29u,  32u,  35u,  38u,  41u,  44u,
     47u,  50u,  53u,  57u,  61u,  65u,  69u,  73u,
     77u,  81u,  85u,  89u,  94u,  99u, 104u, 109u,
    114u, 119u, 124u, 129u, 134u, 140u, 146u, 152u,
    158u, 164u, 170u, 176u, 182u, 188u, 195u, 202u,
    209u, 216u, 223u, 230u, 237u, 244u, 251u, 255u
};

int main(void)
{
    uint8_t previous = 0u;
    uint8_t level;

    for (level = 0u; level < PILL_BRIGHTNESS_LEVELS; level++)
    {
        uint8_t pwm = 0u;
        uint8_t expected = (uint8_t)(((uint16_t)s_datasheet_pwm[level] * PILL_PWM_MAX + 127u) / 255u);

        if ((pill_gamma_to_pwm(level, &pwm) != 0u) ||
            (pwm != expected) ||
            ((level != 0u) && (pwm < previous)))
        {
            printf("[FAIL] gamma level %u: got %u expected %u\n",
                   level, pwm, expected);
            return 1;
        }
        previous = pwm;
    }

    {   /* 顶点恒 = PILL_PWM_MAX（比例缩放保证全模式最大亮度上限） */
        uint8_t pwm = 0u;
        uint8_t expected = (uint8_t)(((uint16_t)255u * PILL_PWM_MAX + 127u) / 255u);

        if ((pill_gamma_to_pwm((uint8_t)(PILL_BRIGHTNESS_LEVELS - 1u), &pwm) != 0u) ||
            (pwm != expected) || (pwm != (uint8_t)PILL_PWM_MAX))
        {
            printf("[FAIL] top level: got %u expected %u (PILL_PWM_MAX=%u)\n",
                   pwm, expected, (unsigned)PILL_PWM_MAX);
            return 1;
        }
    }

    {
        uint8_t pwm = 0u;
        if ((pill_gamma_to_pwm(PILL_BRIGHTNESS_LEVELS, &pwm) == 0u) ||
            (pill_gamma_to_pwm(0u, NULL) == 0u))
        {
            printf("[FAIL] invalid gamma input accepted\n");
            return 1;
        }
    }

    {   /* 二值映射：0 → 0，非 0 → PILL_ON_PWM（不走 gamma 曲线，与分级通道解耦） */
        uint8_t pwm = 0xAAu;
        if ((pill_gamma_binary_to_pwm(0u, &pwm) != 0u) || (pwm != 0u) ||
            (pill_gamma_binary_to_pwm(1u, &pwm) != 0u) ||
            (pwm != (uint8_t)PILL_ON_PWM) ||
            (pill_gamma_binary_to_pwm(PILL_BRIGHTNESS_MAX, &pwm) != 0u) ||
            (pwm != (uint8_t)PILL_ON_PWM) ||
            (pill_gamma_binary_to_pwm(1u, NULL) == 0u))
        {
            printf("[FAIL] binary mapping (got %u expected PILL_ON_PWM=%u)\n",
                   pwm, (unsigned)PILL_ON_PWM);
            return 1;
        }
    }

    puts("C8724 gamma self-test OK");
    return 0;
}
