/**
 * @file      pill_anim_data.c
 * @brief     动画位图数据表源文件（原版位图逐字面量转录）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，仅占位注释）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P5 落地：转录原版 pixpill_anim.cpp 的四张位图（逐字面量一致）
 * <tr><td>2026/10/17  <td>1.2.0    <td>PixPill  <td>P14：开机字幕换 MANGO 横屏字模（29 列 ×6 行）；旧 PIXPILL 36 列数据整块注释保留为恢复区
 * </table>
 */

/*
 * pill_anim_data.c — L3 数据：动画位图 LUT（const，放 FLASH）
 *
 * 数据来源：
 *   - MANGO（P14 开机字幕）：用户提供的 6 行 × 29 列像素图逐列编码——
 *     每列 1 字节，bit5 = 字顶行 gr0、bit0 = 字底行 gr5；字母 M/A/N/G/O 各
 *     5 列，列间 1 空列（29 = 5×5 + 4）。编码在 pill_anim_data.h 有持握方向说明。
 *   - ERR/充电位图：转录自原版 Components/Src/pixpill_anim.cpp
 *     （ERR_BITMAP / CHARGING_BAT_FRAME_BITMAP / CHARGING_BAT_FILL_MASK），
 *     逐字面量转录，勿自行“优化”任何一位。
 *   - [恢复区] 旧开机“PIXPILL”36 列滚动位图：原版 scroll_bitmap，整块注释保留，
 *     回滚时连同 pill_anim_data.h 宏与 pill_anim.c BOOT 分支一并恢复。
 */
#include "pill_anim_data.h"

/* ---- [恢复区] 旧版开机“PIXPILL”滚动位图（P14 已由 MANGO 替换，勿删） ----
 * 与原版一致：每列 bit0=底行、bit15=顶行；2 空列 + PIXPILL 七字 + 间隙。
 * 恢复步骤：取消注释本块 + pill_anim_data.h 的 PILL_ANIM_BOOT_* 宏与 extern +
 * pill_anim.c BOOT 分支的取窗循环。
static const uint16_t pill_anim_scroll_bitmap_old[PILL_ANIM_BOOT_FRAME_COUNT] = {
    0,  // blank
    0,
    // P
    0b0111111111111110,
    0b0100000010000000,
    0b0100000010000000,
    0b0011111100000000,
    0,  // gap
    // I
    0b0100000000000010,
    0b0111111111111110,
    0b0100000000000010,
    0,
    // X
    0b0111100000011110,
    0b0000011001100000,
    0b0000000110000000,
    0b0000011001100000,
    0b0111100000011110,
    0,
    // P
    0b0111111111111110,
    0b0100000010000000,
    0b0100000010000000,
    0b0011111100000000,
    0,
    // I
    0b0100000000000010,
    0b0111111111111110,
    0b0100000000000010,
    0,
    // L
    0b0111111111111110,
    0b0000000000000010,
    0b0000000000000010,
    0b0000000000000010,
    0,
    // L
    0b0111111111111110,
    0b0000000000000010,
    0b0000000000000010,
    0b0000000000000010
};
 * ---- 恢复区结束 ---- */

/* MANGO 开机字幕（29 列 × 6 行；每列 1 字节，bit5=字顶行 gr0）。
 * 字母形（逐行，5 列宽）：
 *   M: #   # / ## ## / # # # / #   # / #   # / #   #
 *   A:  ###  / #   # / #   # / ##### / #   # / #   #
 *   N: #   # / ##  # / # # # / #  ## / #   # / #   #
 *   G:  ###  / #   # / #   # / # ### / #   # /  ###   ← 仅底行内收，第2行为标准形 #   #
 *   O:  ###  / #   # / #   # / #   # / #   # /  ###  */
const uint8_t pill_anim_mango[PILL_ANIM_MANGO_COLS] = {
    /* M */ 0x3F, 0x10, 0x08, 0x10, 0x3F,
    /* 空 */ 0x00,
    /* A */ 0x1F, 0x24, 0x24, 0x24, 0x1F,
    /* 空 */ 0x00,
    /* N */ 0x3F, 0x10, 0x08, 0x04, 0x3F,
    /* 空 */ 0x00,
    /* G */ 0x1E, 0x21, 0x25, 0x25, 0x1E,
    /* 空 */ 0x00,
    /* O */ 0x1E, 0x21, 0x21, 0x21, 0x1E
};

/* ERR 文字（每列 bit17=行0 顶、bit0=行17 底） */
const uint32_t pill_anim_err_bitmap[PILL_ANIM_BITMAP_COLS] = {
    0b001111010010100100,
    0b001000010010100100,
    0b001000010010100100,
    0b001110011100111000,
    0b001000010010100100,
    0b001111011100111000
};

/* 充电电池外框（常亮 0xff） */
const uint32_t pill_anim_charge_frame[PILL_ANIM_BITMAP_COLS] = {
    0b000111111111111000,
    0b000100000000001000,
    0b000100000000001100,
    0b000100000000001100,
    0b000100000000001000,
    0b000111111111111000
};

/* 充电电池内部填充区（呼吸三角波填充） */
const uint32_t pill_anim_charge_fill[PILL_ANIM_BITMAP_COLS] = {
    0b000000000000000000,
    0b000011111100000000,
    0b000011111100000000,
    0b000011111100000000,
    0b000011111100000000,
    0b000000000000000000
};
