/**
 * @file      pill_error_animation_host_test.c
 * @brief     ERn 故障动画的宿主自检
 *
 * 编译（仓库根目录）：
 *     cc -std=c99 -Wall -Wextra test/pill_error_animation_host_test.c \
 *        App/core/pill_anim.c App/core/pill_anim_data.c sim/pill_geometry.c \
 *        -I App/core -I App/sys -I sim -o test/pill_error_animation_host_test
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pill_anim.h"
#include "pill_config.h"

static int s_fail;

#define CHECK(cond, msg)                                                     \
    do                                                                       \
    {                                                                        \
        if (!(cond))                                                         \
        {                                                                    \
            printf("[FAIL] %s (line %d)\n", (msg), __LINE__);               \
            s_fail++;                                                        \
        }                                                                    \
    } while (0)

static uint16_t lit_count(const uint8_t cells[PILL_LED_COUNT])
{
    uint16_t i;
    uint16_t count = 0u;

    for (i = 0u; i < PILL_LED_COUNT; i++)
    {
        if (cells[i] != 0u)
        {
            count++;
        }
    }
    return count;
}

int main(void)
{
    uint8_t er1[PILL_LED_COUNT];
    uint8_t er2[PILL_LED_COUNT];
    uint8_t er3[PILL_LED_COUNT];
    uint8_t frame[PILL_LED_COUNT];

    CHECK(pill_anim_start_error(0u) != 0u, "错误码 0 被拒绝");
    CHECK(pill_anim_start_error(10u) != 0u, "错误码 10 被拒绝");

    CHECK(pill_anim_start_error(1u) == 0u, "ER1 启动");
    CHECK(pill_anim_update(0u, er1) == 0u, "ER1 明亮相位");
    CHECK(lit_count(er1) > 0u, "ER1 图案有亮灯");
    CHECK(pill_anim_update(PILL_ERR_BLINK_MS, frame) == 0u, "ER1 暗相位");
    CHECK(lit_count(frame) == 0u, "暗相位全灭");

    CHECK(pill_anim_start_error(2u) == 0u, "ER2 启动");
    CHECK(pill_anim_update(1000u, er2) == 0u, "ER2 明亮相位");
    CHECK(lit_count(er2) > 0u, "ER2 图案有亮灯");
    CHECK(memcmp(er1, er2, sizeof(er1)) != 0, "不同错误码显示不同图案");

    CHECK(pill_anim_start_error(3u) == 0u, "ER3 启动");
    CHECK(pill_anim_update(2000u, er3) == 0u, "ER3 明亮相位");
    CHECK(lit_count(er3) > 0u, "ER3 图案有亮灯");
    CHECK(memcmp(er1, er3, sizeof(er1)) != 0, "ER1 与 ER3 图案不同");
    CHECK(memcmp(er2, er3, sizeof(er2)) != 0, "ER2 与 ER3 图案不同");

    if (s_fail != 0)
    {
        printf("ERn animation self-test failed: %d\n", s_fail);
        return 1;
    }
    puts("ERn animation self-test OK");
    return 0;
}
