/**
 * @file      pill_anim_data.h
 * @brief     动画位图数据表头文件（帧数与数据声明）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架：仅帧数宏）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P5 落地：改为原版真实数据（程序化位图，共约 120 字节，无 42 帧大表）
 * <tr><td>2026/10/17  <td>1.2.0    <td>PixPill  <td>P14：开机字幕由 PIXPILL 换为 MANGO 横屏滚动（29 列 × 6 行字模，旧数据注释保留）
 * </table>
 */

/*
 * pill_anim_data.h — L3 数据：动画位图 LUT 的声明（数据量大，独立成文件）
 *
 * MANGO 开机字幕（2026-10-17，P14）：
 *   - 数据：29 列 × 6 行字模，每列 1 字节（bit5 = 字顶行 gr0，bit0 = 字底行 gr5）；
 *     5 个 5 列字母 M/A/N/G/O，列间 1 空列（5×5+4 = 29 列）。
 *   - 横屏滚动映射（见 pill_anim.c BOOT 分支）：字形行 gr → 屏列 gr（字顶 = col0，
 *     横持即朝上）；屏行 r 显示条带列 s = offset - r；行 0 端（横屏右缘）滑入、
 *     移向行 17 端（横屏左缘）——横持读作 M→O 左到右，字形端正。
 *   - 总位置 = 29 + 18（屏高）= 47，×58ms ≈ 2726ms。
 * 位元序：
 *   - ERR/充电：每 uint32 = 一列，bit17 = 顶行 row0、bit0 = 底行 row17。
 * 0b 二进制字面量为 GCC 扩展（C23 已标准化），与原版源码写法一致。
 *
 * [恢复区] 旧版开机“PIXPILL”位图（36 列 × 16 行，竖屏横向滚动）数据仍在
 * pill_anim_data.c 中整块注释保留，回滚时连同 .c/.h 宏与 pill_anim.c BOOT
 * 分支一并恢复即可。
 */
#ifndef APP_PILL_ANIM_DATA_H
#define APP_PILL_ANIM_DATA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PILL_ANIM_MANGO_COLS          29u  /**< MANGO 字模列数（5 字 ×5 列 + 4 空列） */
#define PILL_ANIM_MANGO_SCROLL_TOTAL  47u  /**< 横屏滚动总位置数 = 29+18（屏高），×58ms ≈2726ms */
#define PILL_ANIM_BITMAP_COLS         6u   /**< 屏宽（ERR/充电位图按 6 列存储） */

/* [恢复区] 旧版 PIXPILL 开机字幕（已由 MANGO 替换，回滚时恢复 pill_anim_data.c 注释块）
#define PILL_ANIM_BOOT_FRAME_COUNT     36u
#define PILL_ANIM_BOOT_SCROLL_TOTAL    42u
extern const uint16_t pill_anim_scroll_bitmap[PILL_ANIM_BOOT_FRAME_COUNT];
*/

/** MANGO 开机字幕位图（29 列 × 6 行，每列 1 字节，bit5=字顶行） */
extern const uint8_t pill_anim_mango[PILL_ANIM_MANGO_COLS];

/** ERR 文字位图（6 列 × 18 行） */
extern const uint32_t pill_anim_err_bitmap[PILL_ANIM_BITMAP_COLS];

/** 充电电池外框位图（6 列 × 18 行，常亮） */
extern const uint32_t pill_anim_charge_frame[PILL_ANIM_BITMAP_COLS];

/** 充电电池填充区位图（6 列 × 18 行，呼吸填充用） */
extern const uint32_t pill_anim_charge_fill[PILL_ANIM_BITMAP_COLS];

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_ANIM_DATA_H */
