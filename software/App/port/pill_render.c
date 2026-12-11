/**
 * @file      pill_render.c
 * @brief     显示适配层源文件（cells[96] → C8724 坐标与刷屏）
 * @version   1.5.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（架构骨架，函数体为占位）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>P3 落地：HW 后端 push/fill/clear/屏幕控制 + map_test 自检
 * <tr><td>2026/10/09  <td>1.2.0    <td>PixPill  <td>移除 Vofa HOST 后端（Middlewares/Vofa-Lib 整体删除），仅保留 HW 实屏
 * <tr><td>2026/10/15  <td>1.3.0    <td>PixPill  <td>修正 cells 索引 → SEG/GRID 映射为用户硬件表（网表+贴片坐标 96/96 交叉验证），废弃 i%8/i/8 旧公式
 * <tr><td>2026/10/16  <td>1.4.0    <td>PixPill  <td>代码整理：map_test 一次性验证钩子裁剪（A9 已完成 96/96，原码注释保留可恢复）
 * <tr><td>2026/10/19  <td>1.5.0    <td>PixPill  <td>亮度双通道：新增 pill_render_push_binary（二值映射 PILL_ON_PWM，
 *                                                   与分级 gamma 通道解耦），push 与 push_binary 共用静态实现
 * </table>
 */

/*
 * pill_render.c — L2 硬件适配层（系统唯一写屏出口）
 *
 * 后端开关在 pill_config.h（PILL_RENDER_HW_EN）：HW = c8724_basic_* 实屏输出；
 * 开关关闭时各接口为空操作恒 0。
 * （原 Vofa+ 上位机预览 HOST 后端已随 Middlewares/Vofa-Lib 整体移除，2026-10-09。）
 * HW push 走 set_pixel×96 + refresh（与 fill/clear 共用 basic 内部帧缓冲，
 * 保持缓冲一致；不用 display() 直写以免与 set_pixel/refresh 混用失同步）。
 * cells[i] → (grid, seg) 查本文件 s_led_seg/s_led_grid 映射表（用户硬件映射，
 * 已用 hardware/ 网表 + 贴片坐标交叉验证 96/96；旧公式 grid=i%8、seg=i/8
 * 实为 LEDn 网表编号公式（LED1=GRID1/SEG1…），与 cells 物理位置不符，已废弃）。
 * 禁止在本文件之外直接 include C8724 头文件（规则 R4）。
 */
#include "pill_render.h"
#include "pill_gamma.h"
#include "pill_config.h"
#include <stddef.h> /* NULL */
#include <stdio.h>

/* ====硬件映射表：cells[i] → (seg0b, grid0b)====
 * 来源：用户提供的硬件映射表（与原版 pixpill_neighbors_table.h 的
 * SEGMENT INDEX / grid INDEX 表一致）；已用本板
 * hardware/Netlist_Schematic1_2026-10-06.tel（网表）+
 * PickAndPlace_PCB1_2026_10_06.csv（贴片坐标）交叉验证 96/96 吻合：
 *   - 美术行 0~2 → GRID8、3~4 → GRID7、…、15~17 → GRID1（0 基 7..0）；
 *   - 每行内 SEG 见原表（row0=[12][07]、row1=[11..08]、row2=[06..01]、
 *     row3=[12..07]、…、row16=[05..02]、row17=[06][01]）。
 * 物理对应关系：美术 row0 = 贴片 Y 最大行、美术 col 升序 = 贴片 X 降序。
 * 本表为双向对照 map_test 的依据，勿按 LEDn 网表编号（LED1=GRID1/SEG1）
 * 推导 —— cells[0] 实际对应 LED96（GRID8/SEG12），并非 LED1。
 */
static const uint8_t s_led_seg[PILL_LED_COUNT] =
{
    11u,  6u,                       /* row0:  [12][07] */
    10u,  9u,  8u,  7u,             /* row1:  [11][10][09][08] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row2:  [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row3:  [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row4:  [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row5:  [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row6:  [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row7:  [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row8:  [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row9:  [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row10: [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row11: [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row12: [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row13: [12][11][10][09][08][07] */
     5u,  4u,  3u,  2u,  1u,  0u,   /* row14: [06][05][04][03][02][01] */
    11u, 10u,  9u,  8u,  7u,  6u,   /* row15: [12][11][10][09][08][07] */
     4u,  3u,  2u,  1u,             /* row16: [05][04][03][02] */
     5u,  0u                        /* row17: [06][01] */
};

static const uint8_t s_led_grid[PILL_LED_COUNT] =
{
    7u, 7u, 7u, 7u, 7u, 7u, 7u, 7u, 7u, 7u, 7u, 7u, /* row0-2:  GRID8（2+4+6=12 点） */
    6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, /* row3-4:  GRID7（6+6=12 点） */
    5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, 5u, /* row5-6:  GRID6 */
    4u, 4u, 4u, 4u, 4u, 4u, 4u, 4u, 4u, 4u, 4u, 4u, /* row7-8:  GRID5 */
    3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u, 3u, /* row9-10: GRID4 */
    2u, 2u, 2u, 2u, 2u, 2u, 2u, 2u, 2u, 2u, 2u, 2u, /* row11-12: GRID3 */
    1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, 1u, /* row13-14: GRID2 */
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u  /* row15-17: GRID1（6+4+2=12 点） */
};
#if PILL_RENDER_HW_EN
#include "driver_c8724_basic.h" /* C8724 依赖仅存在于本文件（R4） */
#endif
#include "main.h" /* HAL_Delay：map_test 节拍用（L2 允许碰 HAL） */

/**
 * @brief      初始化显示后端
 * @param      无
 * @return     0 成功；1 失败
 */
uint8_t pill_render_init(void)
{
#if PILL_RENDER_HW_EN
    if (c8724_basic_init() != 0u)
    {
        return 1;
    }
#endif
    return 0;
}

/**
 * @brief        push 公共实现（分级/二值双通道共用：同一映射表与刷新流程，
 *               仅 level → PWM 的换算不同）
 * @param[in]    cells 长度 PILL_LED_COUNT 的 0..63 亮度等级数组
 * @param[in]    binary 0 = 分级通道（gamma 曲线）；1 = 二值通道（亮态 PILL_ON_PWM）
 * @return       0 成功；1 失败或参数非法
 */
static uint8_t pill_render_push_impl(const uint8_t cells[PILL_LED_COUNT], uint8_t binary)
{
    uint8_t i;

    if (cells == NULL)
    {
        return 1;
    }
    for (i = 0u; i < PILL_LED_COUNT; i++)
    {
        if (cells[i] >= PILL_BRIGHTNESS_LEVELS)
        {
            return 1u;
        }
    }
#if PILL_RENDER_HW_EN
    for (i = 0u; i < PILL_LED_COUNT; i++)
    {
        uint8_t pwm;
        uint8_t ret = (binary != 0u) ? pill_gamma_binary_to_pwm(cells[i], &pwm)
                                     : pill_gamma_to_pwm(cells[i], &pwm);

        if (ret != 0u)
        {
            return 1u;
        }
        /* cells[i] → (grid, seg)：查映射表（用户硬件映射，网表+贴片坐标验证） */
        if (c8724_basic_set_pixel(s_led_grid[i], s_led_seg[i], pwm) != 0u)
        {
            return 1u;
        }
    }
    if (c8724_basic_refresh() != 0u)
    {
        return 1;
    }
#else
    (void)i;
    (void)binary;
#endif
    return 0;
}

/**
 * @brief        推送一帧 96 字节亮度等级到屏（分级通道：gamma 曲线）
 * @param[in]    cells 长度 PILL_LED_COUNT 的 0..63 亮度等级数组
 * @return       0 成功；1 失败或参数非法
 * @note 分级画面（液体/蜡烛/充电动画呼吸）专用；二值画面走 pill_render_push_binary
 */
uint8_t pill_render_push(const uint8_t cells[PILL_LED_COUNT])
{
    return pill_render_push_impl(cells, 0u);
}

/**
 * @brief        推送一帧非亮即灭（二值）画面到屏
 * @param[in]    cells 长度 PILL_LED_COUNT 的 0..63 亮度等级数组（非 0 一律视为“亮”）
 * @return       0 成功；1 失败或参数非法
 * @note 二值画面（沙/蛇/骰子/方块/生命/数字/开机·关机·ERR 动画）专用：
 *       亮态 PWM = PILL_ON_PWM，不经 gamma 曲线 —— 与分级亮度解耦，大块满亮不刺眼
 */
uint8_t pill_render_push_binary(const uint8_t cells[PILL_LED_COUNT])
{
    return pill_render_push_impl(cells, 1u);
}

/**
 * @brief        全屏填充为指定亮度等级
 * @param[in]    level 亮度等级 0..63
 * @return       0 成功；1 失败
 * @note 由本模块内部展开，保持位图语义一致；实屏开关关闭时为空操作。
 */
uint8_t pill_render_fill(uint8_t level)
{
    uint8_t pwm;

    if (pill_gamma_to_pwm(level, &pwm) != 0u)
    {
        return 1u;
    }
#if PILL_RENDER_HW_EN
    if (c8724_basic_fill(pwm) != 0u)
    {
        return 1;
    }
#else
    (void)pwm;
#endif
    return 0;
}

/**
 * @brief        清屏（全 0）
 * @param        无
 * @return       0 成功；1 失败
 */
uint8_t pill_render_clear(void)
{
    return pill_render_fill(0u); /* 全 0 即清屏 */
}

/**
 * @brief        关闭 LED 输出（C8724 LED on/off 门控，SRAM 内容保留）
 * @param        无
 * @return       0 成功；1 失败
 */
uint8_t pill_render_screen_off(void)
{
#if PILL_RENDER_HW_EN
    return (c8724_basic_screen_off() == 0u) ? 0u : 1u;
#else
    return 0;
#endif
}

/**
 * @brief        恢复 LED 输出
 * @param        无
 * @return       0 成功；1 失败
 */
uint8_t pill_render_screen_on(void)
{
#if PILL_RENDER_HW_EN
    return (c8724_basic_screen_on() == 0u) ? 0u : 1u;
#else
    return 0;
#endif
}

/**
 * @brief        进入芯片低功耗（进船运前调用）
 * @param        无
 * @return       0 成功；1 失败
 */
uint8_t pill_render_sleep(void)
{
#if PILL_RENDER_HW_EN
    return (c8724_basic_sleep() == 0u) ? 0u : 1u;
#else
    return 0;
#endif
}

/**
 * @brief        退出芯片低功耗
 * @param        无
 * @return       0 成功；1 失败
 */
uint8_t pill_render_wakeup(void)
{
#if PILL_RENDER_HW_EN
    return (c8724_basic_wakeup() == 0u) ? 0u : 1u;
#else
    return 0;
#endif
}

/* ---- 原 pill_render_map_test：A9 映射自检钩子（2026-10-16 代码整理裁剪：
   A9 验证已完成 —— 网表 + 贴片坐标交叉核对 96/96，全仓无调用者，链接器已剔除。
   恢复方法：放开下方代码与 pill_render.h 声明；0..95 每点 300ms（约 29s），
   串口索引与肉眼亮点对照。原 doxygen 为“A9 映射自检：单点顺序点亮 + 串口报索引”） ----
uint8_t pill_render_map_test(void)
{
    uint8_t cells[PILL_LED_COUNT];
    uint16_t i;
    uint8_t k;

    for (i = 0u; i < PILL_LED_COUNT; i++)
    {
        for (k = 0u; k < PILL_LED_COUNT; k++)
        {
            cells[k] = 0u;
        }
        cells[i] = PILL_BRIGHTNESS_MAX;
        if (pill_render_push(cells) != 0u)
        {
            return 1;
        }
        // 报 1 基 SEG/GRID 编号，直接对照用户硬件映射表（原行内注释改用双斜线：外层恢复区为块注释，星号写法会提前终止）
        PILL_LOG("[map_test] cell %u/95 (grid=%u seg=%u)\r\n",
                 (unsigned)i, (unsigned)(1u + s_led_grid[i]),
                 (unsigned)(1u + s_led_seg[i]));
        HAL_Delay(300);
    }
    return pill_render_clear();
}
---- 恢复区结束 ---- */
