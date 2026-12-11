/**
 * @file      pill_gamma.c
 * @brief     C8724 64 级 gamma 映射（datasheet 原表 + PILL_PWM_MAX 比例限幅，编译期折算入表）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/09  <td>1.0.0    <td>PixPill  <td>first upload（datasheet §16 的 C0..C63 → PWM 直接查表）
 * <tr><td>2026/10/18  <td>1.1.0    <td>PixPill  <td>亮度限幅整改：恢复 datasheet 原表为生效表，输出按
 *                                                   PILL_PWM_MAX 比例缩放（(pwm×MAX+127)/255 四舍五入）——
 *                                                   最高亮度由 pill_config.h 单宏控制；此前手调的柔化限亮表
 *                                                   （尾部 191）退役为注释考古
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>缩放编译期化：表项改由 PILL_GAMMA_SCALE 宏包裹 datasheet
 *                                                   原值，整数常量表达式在编译期折算入表 —— 运行时纯查表，
 *                                                   删掉每点一次的乘除
 * <tr><td>2026/10/19  <td>1.3.0    <td>PixPill  <td>新增 pill_gamma_binary_to_pwm：非亮即灭映射（非 0 等级 →
 *                                                   PILL_ON_PWM，不经 gamma 曲线），二值/分级亮度双通道解耦
 * </table>
 */
#include "pill_gamma.h"
#include "pill_config.h"
#include <stddef.h> /* NULL */

/* 编译期比例缩放（非截断）：datasheet 原值 × PILL_PWM_MAX / 255，四舍五入。
 * 表元素全部是整数常量表达式 → 初值在编译期折算完毕，运行时纯查表零运算：
 * - 保留 0..63 全部层次（截断会把 54..63 十个高级并成一档，流体/火焰高光塌档）；
 * - 顶点恒 = PILL_PWM_MAX；push/fill 两条上屏路径都经本表 → 全模式单点覆盖；
 * - 上限只改 pill_config.h 的 PILL_PWM_MAX（0..255；255 = 不限亮），重编译即重新生成；
 * - 溢出核算：255×255+127 = 65152 < 2^31（合法域内任意 PILL_PWM_MAX 安全）。 */
#define PILL_GAMMA_SCALE(raw)  (((raw) * PILL_PWM_MAX + 127u) / 255u)

/* 数据来源：BSP/C8724/datasheet/md-C8724QP.md §16，C0..C63 对应 PWM 值
 *（括号内为 datasheet 原值，缩放由上式编译期完成）。 */
static const uint8_t s_gamma_pwm[PILL_BRIGHTNESS_LEVELS] = {
    PILL_GAMMA_SCALE(  0u), PILL_GAMMA_SCALE(  1u), PILL_GAMMA_SCALE(  2u), PILL_GAMMA_SCALE(  3u),
    PILL_GAMMA_SCALE(  4u), PILL_GAMMA_SCALE(  5u), PILL_GAMMA_SCALE(  6u), PILL_GAMMA_SCALE(  7u),
    PILL_GAMMA_SCALE(  8u), PILL_GAMMA_SCALE( 10u), PILL_GAMMA_SCALE( 12u), PILL_GAMMA_SCALE( 14u),
    PILL_GAMMA_SCALE( 16u), PILL_GAMMA_SCALE( 18u), PILL_GAMMA_SCALE( 20u), PILL_GAMMA_SCALE( 22u),
    PILL_GAMMA_SCALE( 24u), PILL_GAMMA_SCALE( 26u), PILL_GAMMA_SCALE( 29u), PILL_GAMMA_SCALE( 32u),
    PILL_GAMMA_SCALE( 35u), PILL_GAMMA_SCALE( 38u), PILL_GAMMA_SCALE( 41u), PILL_GAMMA_SCALE( 44u),
    PILL_GAMMA_SCALE( 47u), PILL_GAMMA_SCALE( 50u), PILL_GAMMA_SCALE( 53u), PILL_GAMMA_SCALE( 57u),
    PILL_GAMMA_SCALE( 61u), PILL_GAMMA_SCALE( 65u), PILL_GAMMA_SCALE( 69u), PILL_GAMMA_SCALE( 73u),
    PILL_GAMMA_SCALE( 77u), PILL_GAMMA_SCALE( 81u), PILL_GAMMA_SCALE( 85u), PILL_GAMMA_SCALE( 89u),
    PILL_GAMMA_SCALE( 94u), PILL_GAMMA_SCALE( 99u), PILL_GAMMA_SCALE(104u), PILL_GAMMA_SCALE(109u),
    PILL_GAMMA_SCALE(114u), PILL_GAMMA_SCALE(119u), PILL_GAMMA_SCALE(124u), PILL_GAMMA_SCALE(129u),
    PILL_GAMMA_SCALE(134u), PILL_GAMMA_SCALE(140u), PILL_GAMMA_SCALE(146u), PILL_GAMMA_SCALE(152u),
    PILL_GAMMA_SCALE(158u), PILL_GAMMA_SCALE(164u), PILL_GAMMA_SCALE(170u), PILL_GAMMA_SCALE(176u),
    PILL_GAMMA_SCALE(182u), PILL_GAMMA_SCALE(188u), PILL_GAMMA_SCALE(195u), PILL_GAMMA_SCALE(202u),
    PILL_GAMMA_SCALE(209u), PILL_GAMMA_SCALE(216u), PILL_GAMMA_SCALE(223u), PILL_GAMMA_SCALE(230u),
    PILL_GAMMA_SCALE(237u), PILL_GAMMA_SCALE(244u), PILL_GAMMA_SCALE(251u), PILL_GAMMA_SCALE(255u)
};
#undef PILL_GAMMA_SCALE

/* ----考古：手调柔化限亮表（2026-10-18 一度作为生效表，整体压暗 + 尾部 191）----
 * 该方案把“舒适亮度上限”埋进 64 个表格常数：调一次上限要手改全表，且生效表
 * 不再是 datasheet 真值（pill_gamma_host_test 的 §16 回归失效）。已由
 * PILL_PWM_MAX 编译期缩放方案替代（本文件 v1.1.0/v1.2.0）；如需临时回到该曲线：
 * 把下方数组直接作为生效表使用（不套 PILL_GAMMA_SCALE）即可 ——
 * 注意 pill_gamma_host_test 会随之变红（它按 datasheet×宏 交叉验证）。
static const uint8_t s_gamma_pwm_legacy[PILL_BRIGHTNESS_LEVELS] = {
      0u,   1u,   2u,   2u,   3u,   4u,   5u,   5u,
      6u,   8u,   9u,  11u,  12u,  14u,  15u,  17u,
     18u,  20u,  22u,  24u,  26u,  29u,  31u,  33u,
     35u,  38u,  40u,  43u,  46u,  49u,  52u,  55u,
     58u,  61u,  64u,  67u,  71u,  74u,  78u,  82u,
     86u,  89u,  93u,  97u, 101u, 105u, 110u, 114u,
    119u, 123u, 128u, 132u, 137u, 141u, 146u, 152u,
    157u, 162u, 167u, 173u, 178u, 183u, 188u, 191u
};
---- 恢复区结束 ---- */

uint8_t pill_gamma_to_pwm(uint8_t level, uint8_t *pwm)
{
    if ((pwm == 0) || (level >= PILL_BRIGHTNESS_LEVELS))
    {
        return 1u;
    }
    /* 纯查表：缩放已在编译期折算入表（见表前 PILL_GAMMA_SCALE，v1.2.0） */
    *pwm = s_gamma_pwm[level];
    return 0u;
}

uint8_t pill_gamma_binary_to_pwm(uint8_t level, uint8_t *pwm)
{
    if (pwm == NULL)
    {
        return 1u;
    }
    /* 非亮即灭（二值）映射：非 0 等级一律 → PILL_ON_PWM（0..255 契约），
     * 不走 gamma 曲线 —— 与分级通道（PILL_PWM_MAX 缩放表）解耦，
     * 二值/分级亮度各由一个宏单独控制。 */
    *pwm = (level != 0u) ? (uint8_t)PILL_ON_PWM : 0u;
    return 0u;
}

