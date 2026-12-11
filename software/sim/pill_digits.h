/**
 * @file      pill_digits.h
 * @brief     可移植躺平分数数字渲染头文件（3×5 字体旋转 90°，蛇/方块共用）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-17
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P13 整改：分数横屏躺平显示，两数间隔 2 行）
 * </table>
 */

/*
 * pill_digits.h — L1 可移植核心（规则 R3：零 HAL/BSP）
 *
 * 布局（2026-10-17 与用户确认）：分数以“数字躺平”横屏显示——
 *   每个数字 = 3×5 字体旋转 90° 后的 5 列宽 × 3 行高；
 *   两数竖排、间隔 2 行，整体 8 行居中：
 *     个位 行 5..7，行 8..9 空，十位 行 10..12，均占列 0..4。
 *   横持（顺时针转 90°：col0 朝上、行17 在左缘）读作 左=十位 右=个位，
 *   与开机动画 MANGO 同一持握方向。
 * 字形朝向：字顶 → col0（横屏朝上）；字左 → 高行号（横屏朝左）。
 * 映射：字形(gr,gc) → 屏(行 = R + 2 - gc, 列 = gr)，gr 0..4、gc 0..2。
 * 依赖边界：仅 <stdint.h>（宿主 cc 可自测）。
 */
#ifndef SIM_PILL_DIGITS_H
#define SIM_PILL_DIGITS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PILL_DIGIT_W      5u /**< 躺平后单数字占宽（列数） */
#define PILL_DIGIT_H      3u /**< 躺平后单数字占高（行数） */
#define PILL_DIGIT_GAP    2u /**< 两数间隔（行数） */
#define PILL_DIGIT_R_UNIT 5u /**< 个位块起始行 */
#define PILL_DIGIT_R_TENS 10u /**< 十位块起始行（5+3+2） */

/**
 * @brief        渲染两位躺平分数到 cells 缓冲（不清屏，只点亮字形像素）
 * @param[out]   *cells 96 字节显示缓冲（行主序）
 * @param[in]    cols 列数（屏宽，6）
 * @param[in]    score 分数（>=100 饱和显示 99）
 * @param[in]    *cell_map 压缩映射表（格索引→LED 索引；NULL = 直接行主序索引）
 * @return       无
 * @note 消费方负责先清屏；字形像素恒为最大亮度等级 63。行 5..12 在 000# 胶囊 mask 上全宽有效。
 */
void pill_digits_score_draw(uint8_t *cells, uint8_t cols, uint16_t score,
                            const uint16_t *cell_map);

#ifdef __cplusplus
}
#endif

#endif /* SIM_PILL_DIGITS_H */
