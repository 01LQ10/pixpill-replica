/**
 * @file      pill_digits.c
 * @brief     可移植躺平分数数字渲染源文件（3×5 字体旋转 90°，蛇/方块共用）
 * @version   1.1.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P13：字体自 snake_sim 抽出 + 躺平布局渲染）
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>修渲染截断：draw_one 的 gr 循环误用 PILL_DIGIT_H(3) 作上限，
 *                                                   字形 5 行只画了前 3 行（右侧 2 列恒灭）→ 分数显示错乱；改用 PILL_DIGIT_W(5)
 * </table>
 */

/*
 * pill_digits.c — L1 可移植核心（规则 R3：零 HAL/BSP）
 *
 * 3×5 点阵字体（与原 snake_sim.c 同一份，bit2=左列 bit1=中列 bit0=右列，
 * 每位 5 行）；渲染时字形旋转 90°：gr→列、gc→行反向（见 pill_digits.h 布局注释）。
 * 允许 include：本模块头 + <stddef.h>。
 */
#include "pill_digits.h"
#include "pill_brightness.h"

#include <stddef.h>

#define PILL_DIGIT_INVALID 0xFFFFu /**< cell_map 中无效格（墙）标记 */

/**
 * @brief  3×5 点阵数字字体（bit2=左列 bit1=中列 bit0=右列；每位 5 行）
 */
static const uint8_t s_font[10u * 5u] = { /* 10 个数字 × 每个 5 行 */
    7u, 5u, 5u, 5u, 7u, /* 0 */
    2u, 6u, 2u, 2u, 7u, /* 1 */
    7u, 1u, 7u, 4u, 7u, /* 2 */
    7u, 1u, 7u, 1u, 7u, /* 3 */
    5u, 5u, 7u, 1u, 1u, /* 4 */
    7u, 4u, 7u, 1u, 7u, /* 5 */
    7u, 4u, 7u, 5u, 7u, /* 6 */
    7u, 1u, 1u, 1u, 1u, /* 7 */
    7u, 5u, 7u, 5u, 7u, /* 8 */
    7u, 5u, 7u, 1u, 7u  /* 9 */
};

/**
 * @brief        渲染一个躺平数字到指定块（5 列 × 3 行）
 * @param[out]   *cells 96 字节显示缓冲
 * @param[in]    cols 列数
 * @param[in]    digit 0..9
 * @param[in]    r0 块起始行
 * @param[in]    *cell_map 压缩映射表（NULL = 直接行主序索引）
 * @return       无
 */
static void draw_one(uint8_t *cells, uint8_t cols, uint8_t digit, uint8_t r0,
                     const uint16_t *cell_map)
{
    uint8_t gr;

    for (gr = 0u; gr < PILL_DIGIT_W; gr++) /* 字形行 → 屏列（gr 上限 = 字形行数 = 躺平后占宽；
                                            * 误写成 PILL_DIGIT_H 会只画前 3 行，2026-10-17 已修） */
    {
        uint8_t gc;

        for (gc = 0u; gc < 3u; gc++) /* 字形列 → 屏行反向（字左 gc=0 → 块内高行号） */
        {
            uint8_t bits = s_font[(uint16_t)digit * 5u + gr];

            if ((bits & (uint8_t)(1u << (2u - gc))) != 0u)
            {
                uint8_t row = (uint8_t)(r0 + (2u - gc));
                uint16_t cell = (uint16_t)row * cols + gr;

                if (cell_map != NULL)
                {
                    if (cell_map[cell] != PILL_DIGIT_INVALID)
                    {
                        cells[cell_map[cell]] = PILL_BRIGHTNESS_MAX;
                    }
                }
                else
                {
                    cells[cell] = PILL_BRIGHTNESS_MAX;
                }
            }
        }
    }
}

void pill_digits_score_draw(uint8_t *cells, uint8_t cols, uint16_t score,
                            const uint16_t *cell_map)
{
    uint8_t tens;
    uint8_t units;

    if (cells == NULL)
    {
        return;
    }
    if (score > 99u)
    {
        score = 99u; /* 饱和显示 */
    }
    tens  = (uint8_t)(score / 10u);
    units = (uint8_t)(score % 10u);

    draw_one(cells, cols, units, PILL_DIGIT_R_UNIT, cell_map);
    draw_one(cells, cols, tens, PILL_DIGIT_R_TENS, cell_map);
}
