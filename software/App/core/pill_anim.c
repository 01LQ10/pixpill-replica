/**
 * @file      pill_anim.c
 * @brief     动画播放器源文件（开机/关机/充电/ERR，时间驱动）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P5 落地：四类动画程序化播放（移植自原版 pixpill_anim.cpp）
 * <tr><td>2026/10/17  <td>1.2.0    <td>PixPill  <td>P14：BOOT 换 MANGO 横屏滚动（字形行→屏列，47 位置 ×58ms）
 * <tr><td>2026/10/18  <td>1.3.0    <td>PixPill  <td>ERR 覆盖层支持 ERn 编码图案
 * </table>
 */

/*
 * pill_anim.c — L3 纯逻辑：原版 PixPillAnim 的 C 化（时间注入，不碰 HAL）
 *
 * 移植自原版 pixpill_anim.cpp，行为逐项对齐（BOOT 已于 P14 换为 MANGO，见下）：
 *   - BOOT：MANGO 29 列字模在 47 个滚动位置横屏取窗（47×58ms ≈2726ms）——
 *     屏行 r 显示字模列 s = offset - r，字形行 gr → 屏列 gr（字顶 = col0）；
 *     行 0 端（横持右缘）滑入、移向行 17 端（横持左缘），横持读作 M→O 左到右；
 *     完成后自动停止并输出全 0（[恢复区] 旧 36 列 PIXPILL 竖屏滚动见 pill_anim_data.c）；
 *   - SHUTDOWN：600ms 内按行号 0→17 逐行熄灭，完成后自动停止；
 *   - ERR：ERn 或兼容 ERR 位图按 500ms 周期（250 on/off，PILL_ERR_BLINK_MS）闪烁，不自终止，须 stop；
 *   - CHARGE：电池外框常亮 + 填充区 1s 三角波呼吸，不自终止，由 fsm 播 4s 停止。
 * 与原版差异（已确认的裁剪决策）：砍掉 LED_STATUS 呼吸灯（本板无独立指示灯）。
 *
 * (row,col) → cells[96] 索引经反查 LUT（与原版 _row_col_to_led 等价），
 * LUT 由 mask 行主序枚举派生 —— 与 pill_geometry 的 PILL_ROW/PILL_COL 表
 * 同构（A9 已核对：网表+贴片坐标 96/96）。依赖边界：仅 <stdint.h>/L1（R3）。
 */
#include "pill_anim.h"
#include "pill_anim_data.h"
#include "pill_config.h"
#include "pill_geometry.h"
#include "pill_brightness.h"
#include <stddef.h>
#include <string.h>

#define PILL_ANIM_SHUTDOWN_MS   600u   /**< 关机动画总时长（原版 ~600ms） */
#define PILL_ANIM_CHARGE_CYCLE  1000u  /**< 充电呼吸周期（原版 1.0s 三角波） */

static uint8_t  s_active;      /**< 有动画在播 */
static uint8_t  s_id;          /**< 当前动画 id */
static uint8_t  s_error_code;  /**< ERR 动画编号；0 表示兼容旧 ERR 位图 */
static uint8_t  s_baseline_ok; /**< 时间基线已建立（首个 update 时打点） */
static uint32_t s_start_ms;    /**< 启动时刻 */

static int8_t  s_lut[18][6];   /**< (row,col) → cells 索引，-1 = 屏蔽格 */
static uint8_t s_lut_ready;    /**< LUT 已构建 */

/**
 * @brief      构建 (row,col) → LED 索引反查表（mask 行主序枚举 = LED 索引序）
 * @param      无
 * @return     无
 */
static void pill_anim_lut_init(void)
{
    const liquid_geometry_t *geom = pill_liquid_geometry();
    uint16_t idx = 0u;
    uint8_t r;
    uint8_t c;

    if (s_lut_ready != 0u)
    {
        return;
    }
    for (r = 0u; r < 18u; r++)
    {
        for (c = 0u; c < 6u; c++)
        {
            s_lut[r][c] = -1;
        }
    }
    for (r = 0u; r < geom->rows; r++)
    {
        for (c = 0u; c < geom->cols; c++)
        {
            if ((geom->mask[(uint16_t)r * geom->cols + c] != 0u) && (idx < PILL_LED_COUNT))
            {
                s_lut[r][c] = (int8_t)idx;
                idx++;
            }
        }
    }
    s_lut_ready = 1u;
}

/**
 * @brief      写一个 (row,col) 格子（屏蔽格忽略）
 * @param[out] out 输出缓冲
 * @param[in]  r 行 0..17
 * @param[in]  c 列 0..5
 * @param[in]  level 亮度等级（0..63）
 * @return     无
 */
static void pill_anim_px(uint8_t out[PILL_LED_COUNT], uint8_t r, uint8_t c, uint8_t level)
{
    int8_t idx;

    pill_anim_lut_init();
    if ((r >= 18u) || (c >= 6u))
    {
        return;
    }
    idx = s_lut[r][c];
    if (idx >= 0)
    {
        out[(uint16_t)idx] = level;
    }
}

/**
 * @brief      按 18 位/列位图画一整张（bit17=行0，原版 _draw_bitmap 语义）
 * @param[out] out 输出缓冲（须先清 0，若需要全清）
 * @param[in]  bitmap 6 列位图
 * @param[in]  level 亮度等级（0..63）
 * @return     无
 */
static void pill_anim_draw_bitmap(uint8_t out[PILL_LED_COUNT],
                                  const uint32_t bitmap[PILL_ANIM_BITMAP_COLS],
                                  uint8_t level)
{
    uint8_t col;
    uint8_t row;

    for (col = 0u; col < PILL_ANIM_BITMAP_COLS; col++)
    {
        uint32_t bits = bitmap[col];
        for (row = 0u; row < 18u; row++)
        {
            if ((bits & (1UL << (17u - row))) != 0UL)
            {
                pill_anim_px(out, row, col, level);
            }
        }
    }
}

/**
 * @brief      以横持方向绘制一个 3×5 ERn 字形
 * @param[out] out 输出缓冲
 * @param[in]  glyph 字符 E、R 或数字 1..9
 * @param[in]  row0 字形占用的起始屏行
 * @return     无
 */
static void pill_anim_draw_error_glyph(uint8_t out[PILL_LED_COUNT],
                                       char glyph, uint8_t row0)
{
    static const uint8_t digits[10][5] = {
        {7u, 5u, 5u, 5u, 7u}, {2u, 6u, 2u, 2u, 7u},
        {7u, 1u, 7u, 4u, 7u}, {7u, 1u, 7u, 1u, 7u},
        {5u, 5u, 7u, 1u, 1u}, {7u, 4u, 7u, 1u, 7u},
        {7u, 4u, 7u, 5u, 7u}, {7u, 1u, 1u, 1u, 1u},
        {7u, 5u, 7u, 5u, 7u}, {7u, 5u, 7u, 1u, 7u}
    };
    static const uint8_t e_glyph[5] = {7u, 4u, 6u, 4u, 7u};
    static const uint8_t r_glyph[5] = {6u, 5u, 6u, 5u, 5u};
    const uint8_t *rows;
    uint8_t gr;

    if (glyph == 'E')
    {
        rows = e_glyph;
    }
    else if (glyph == 'R')
    {
        rows = r_glyph;
    }
    else if ((glyph >= '0') && (glyph <= '9'))
    {
        rows = digits[(uint8_t)(glyph - '0')];
    }
    else
    {
        return;
    }

    for (gr = 0u; gr < 5u; gr++)
    {
        uint8_t gc;
        for (gc = 0u; gc < 3u; gc++)
        {
            if ((rows[gr] & (uint8_t)(1u << (2u - gc))) != 0u)
            {
                pill_anim_px(out, (uint8_t)(row0 + (2u - gc)), gr, PILL_BRIGHTNESS_MAX);
            }
        }
    }
}

/**
 * @brief      绘制 ERn 错误编号（横持时从左向右阅读）
 * @param[out] out 输出缓冲
 * @param[in]  code 单位数错误码
 * @return     无
 */
static void pill_anim_draw_error_code(uint8_t out[PILL_LED_COUNT], uint8_t code)
{
    pill_anim_draw_error_glyph(out, 'E', 12u);
    pill_anim_draw_error_glyph(out, 'R', 7u);
    pill_anim_draw_error_glyph(out, (char)('0' + code), 2u);
}

/**
 * @brief      启动指定动画（重置进度，时间基线在首个 update 时建立）
 * @param[in]  id 动画标识
 * @return     0 成功；1 无效 id
 */
uint8_t pill_anim_start(pill_anim_id_t id)
{
    if ((uint8_t)id > (uint8_t)PILL_ANIM_ERR)
    {
        return 1;
    }
    if (id == PILL_ANIM_ERR)
    {
        s_error_code = 0u;
    }
    s_id          = (uint8_t)id;
    s_active      = 1u;
    s_baseline_ok = 0u; /* 首个 update(now) 作为 t0，避免 start 侧取时间 */
    return 0;
}

uint8_t pill_anim_start_error(uint8_t code)
{
    if ((code == 0u) || (code > 9u))
    {
        return 1u;
    }
    if (pill_anim_start(PILL_ANIM_ERR) != 0u)
    {
        return 1u;
    }
    s_error_code = code;
    return 0u;
}

/**
 * @brief      停止当前动画（未激活为无操作）
 * @param      无
 * @return     无
 */
void pill_anim_stop(void)
{
    s_active      = 0u;
    s_baseline_ok = 0u;
}

/**
 * @brief      查询是否有动画在播
 * @param      无
 * @return     1 播放中；0 无
 */
uint8_t pill_anim_active(void)
{
    return s_active;
}

/**
 * @brief        推进动画并输出当前帧
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @param[out]   out 96 字节输出缓冲（LED 索引序），不允许为 NULL
 * @return       0 进行中；1 已完成或本就未激活（out 已写全 0）
 */
uint8_t pill_anim_update(uint32_t now_ms, uint8_t out[PILL_LED_COUNT])
{
    uint32_t elapsed;
    uint8_t r;
    uint8_t c;

    if (out == NULL)
    {
        return 1;
    }
    if (s_active == 0u)
    {
        (void)memset(out, 0, PILL_LED_COUNT);
        return 1;
    }
    if (s_baseline_ok == 0u)
    {
        s_start_ms    = now_ms;
        s_baseline_ok = 1u;
    }
    elapsed = now_ms - s_start_ms;

    switch (s_id)
    {
        case (uint8_t)PILL_ANIM_BOOT:
        {
            /* MANGO 29 列字模在 47 个位置横屏滚动（P14）：
             * 屏行 r 显示字模列 s = offset - r（行 0 端 = 横持右缘，滑入后移向行 17 端）；
             * 字形行 gr → 屏列 gr（bit5-gr = 字顶 gr0 → col0 = 横持朝上）；
             * offset 由 0 增至 46（= 29+18-1），尾部 18 个位置自然清空。 */
            const uint32_t total = PILL_ANIM_MANGO_SCROLL_TOTAL; /* 47 */
            const uint32_t max_ms = total * PILL_BOOT_FRAME_MS; /* 47×58 */
            uint32_t offset;
            uint8_t row;

            if (elapsed >= max_ms)
            {
                (void)memset(out, 0, PILL_LED_COUNT);
                pill_anim_stop();
                return 1;
            }
            offset = elapsed / PILL_BOOT_FRAME_MS;
            (void)memset(out, 0, PILL_LED_COUNT);
            for (row = 0u; row < 18u; row++)
            {
                int32_t s = (int32_t)offset - (int32_t)row; /* 本屏行对应的字模列 */
                uint8_t bits;
                uint8_t gr;

                if ((s < 0) || (s >= (int32_t)PILL_ANIM_MANGO_COLS))
                {
                    continue;
                }
                bits = pill_anim_mango[s];
                for (gr = 0u; gr < 6u; gr++)
                {
                    if ((bits & (uint8_t)(1u << (5u - gr))) != 0u)
                    {
                        pill_anim_px(out, row, gr, PILL_BRIGHTNESS_MAX); /* 字形行 gr → 屏列 gr */
                    }
                }
            }
            return 0;
        }

        case (uint8_t)PILL_ANIM_SHUTDOWN:
        {
            uint8_t erase_row;

            if (elapsed >= PILL_ANIM_SHUTDOWN_MS)
            {
                (void)memset(out, 0, PILL_LED_COUNT);
                pill_anim_stop();
                return 1;
            }
            erase_row = (uint8_t)(((uint32_t)elapsed * 17u) / PILL_ANIM_SHUTDOWN_MS);
            (void)memset(out, 0, PILL_LED_COUNT);
            for (r = 0u; r < 18u; r++)
            {
                for (c = 0u; c < 6u; c++)
                {
                    if (r <= erase_row)
                    {
                        pill_anim_px(out, r, c, 0u);     /* 已熄 */
                    }
                    else
                    {
                        pill_anim_px(out, r, c, PILL_BRIGHTNESS_MAX);   /* 仍亮 */
                    }
                }
            }
            return 0;
        }

        case (uint8_t)PILL_ANIM_ERR:
        {
            uint32_t cycle = elapsed % (2u * PILL_ERR_BLINK_MS); /* 原版 500ms 周期 */

            (void)memset(out, 0, PILL_LED_COUNT);
            if (cycle < PILL_ERR_BLINK_MS)
            {
                if (s_error_code == 0u)
                {
                    pill_anim_draw_bitmap(out, pill_anim_err_bitmap, PILL_BRIGHTNESS_MAX);
                }
                else
                {
                    pill_anim_draw_error_code(out, s_error_code);
                }
            }
            /* 暗半周保持全 0；ERR 不自终止 */
            return 0;
        }

        case (uint8_t)PILL_ANIM_CHARGE:
        {
            uint32_t t = elapsed % PILL_ANIM_CHARGE_CYCLE;
            uint32_t half = (t < (PILL_ANIM_CHARGE_CYCLE / 2u)) ? t
                                                                : (PILL_ANIM_CHARGE_CYCLE - t);
            uint8_t level = (uint8_t)((half * PILL_BRIGHTNESS_MAX) /
                                      (PILL_ANIM_CHARGE_CYCLE / 2u));

            (void)memset(out, 0, PILL_LED_COUNT);
            pill_anim_draw_bitmap(out, pill_anim_charge_frame, PILL_BRIGHTNESS_MAX); /* 外框常亮 */
            pill_anim_draw_bitmap(out, pill_anim_charge_fill, level); /* 填充呼吸（后画覆盖同格，与原版一致） */
            return 0;
        }

        default:
            pill_anim_stop();
            (void)memset(out, 0, PILL_LED_COUNT);
            return 1;
    }
}
