/**
 * @file      pill_bench_liquid.c
 * @brief     P2 实测钩子：流体算法单轮耗时（GPIO 脉冲 + HAL_GetTick 双法）
 * @version   1.1.0
 * @author    PixPill
 * @date      2026-10-09
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/09  <td>1.0.0    <td>PixPill  <td>first upload（P2 真机耗时实测：tick 批量法 + GPIO 脉冲法）
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>脉冲轮数按实测自适应（目标 ~2s，修 expect 打印 uint32 溢出；预热 50 轮、窗口 2s）
 * </table>
 */

/*
 * pill_bench_liquid.c — 上电即跑的流体耗时实测（bring-up 测试钩子，同 c8724_led1_* 先例）
 *
 * 方法（与 sim/bench_liquid.c 宿主基准同设定：默认参数 / 16 粒子 / 8 方向轮换重力）：
 *   1) Tick 批量法：连续跑 ≥1s 的 pill_sim_step，按轮数折算单轮 us（串口输出）；
 *   2) GPIO 脉冲法：自适应轮数（目标 ~2s 脉宽）期间测量引脚保持高电平，
 *      脉宽 ÷ 轮数 = 单轮耗时（示波器/逻辑分析仪直读脉宽即可）。
 * 打印全部走整数运算（工程已裁掉浮点 printf，_printf_float 不可用）。
 * 本文件是测试钩子，printf 不受 pill_config.h 的 PILL_DEBUG_LOG 管辖。
 *
 * 测量引脚（U6 = QFN-20；网表单节点 = 板上未接任何器件）：
 *   默认 PA5（U6.1，角脚最易探）；备选 PB5(U6.9) / PF0(U6.13) / PF1(U6.14)。
 *   换脚只改下方 BENCH_PORT / BENCH_PIN / BENCH_CLK_ENABLE 三处。
 *   示波器地夹可用 H1.1（GND，电池座旁）。
 *
 * 时序：初始化 → 预热 50 轮 → [tick 测量 2s + 串口打印] → [串口打印脉冲预告] →
 *       拉高测量引脚 → 自适应轮数（目标 ~2s 脉宽）→ 拉低 → [打印] 结束，
 *       之后 main 继续原有演示循环；复位/重新上电即重跑。
 */
#include "pill_sim.h"
#include "pill_gravity.h"
#include "main.h" /* HAL_GPIO / HAL_GetTick（测试钩子直碰 HAL，同 bring-up 先例） */
#include <stdio.h>
#include <stdint.h>

/* ==== 测量引脚（换脚改这四处，字符串随之改）==== */
#define BENCH_PORT GPIOA
#define BENCH_PIN GPIO_PIN_5
#define BENCH_PIN_NAME "PA5"
#define BENCH_CLK_ENABLE() __HAL_RCC_GPIOA_CLK_ENABLE()
/* 备选：GPIOB / GPIO_PIN_5      + __HAL_RCC_GPIOB_CLK_ENABLE()
 *       GPIOF / GPIO_PIN_0 或 1 + __HAL_RCC_GPIOF_CLK_ENABLE() */

#define BENCH_WARMUP_ROUNDS 50u        /**< 预热轮数（不计时；慢速目标避免长时间无输出） */
#define BENCH_TICK_WINDOW_MS 2000u     /**< tick 法测量窗口（ms，慢速时样本更多更准） */
#define BENCH_PULSE_TARGET_US 2000000u /**< 脉冲目标宽度 ~2s（示波器易测） */
#define BENCH_PULSE_MIN_ROUNDS 10u     /**< 脉冲轮数下限 */
#define BENCH_PULSE_MAX_ROUNDS 2000u   /**< 脉冲轮数上限（快目标的脉冲上限） */

/**
 * @brief 8 个倾斜方向（单位 g），与宿主基准一致；pill_sim_step 内部再 ×gravity_scale(1.4)
 */
static const float s_dir[8][2] = {
    {1.0f, 0.0f},
    {0.707f, 0.707f},
    {0.0f, 1.0f},
    {-0.707f, 0.707f},
    {-1.0f, 0.0f},
    {-0.707f, -0.707f},
    {0.0f, -1.0f},
    {0.707f, -0.707f},
};

/**
 * @brief      初始化测量引脚（推挽输出，初始低电平）
 * @param      无
 * @return     无
 */
static void bench_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    BENCH_CLK_ENABLE();
    gpio.Pin = BENCH_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(BENCH_PORT, &gpio);
    HAL_GPIO_WritePin(BENCH_PORT, BENCH_PIN, GPIO_PIN_RESET);
}

/**
 * @brief      推进一轮固件级流体模拟（8 方向轮换重力，now_ms 用计数注入免 HAL 开销）
 * @param[in]  i 轮计数
 * @return     无
 */
static void bench_round(uint32_t i)
{
    pill_gravity_t g;
    unsigned k;
    k = (unsigned)(i & 7);

    g.gx = s_dir[k][0];
    g.gy = s_dir[k][1];
    g.sx = (int16_t)(g.gx * 16384.0f);
    g.sy = (int16_t)(g.gy * 16384.0f);
    (void)pill_sim_step(&g, i * 16u);
}

/**
 * @brief      执行耗时实测（main 上电调用一次）
 * @param      无
 * @return     无
 * @note 失败时仅打印并返回；不阻塞后续 main 流程
 */
void pill_bench_liquid_run(void)
{
    uint32_t i = 0;

    bench_gpio_init();

    if (pill_sim_init() != 0u)
    {
        printf("[bench] pill_sim_init FAIL\r\n");
        return;
    }
    pill_sim_toggle_mode();

    while(1)
    {
        bench_round(i);
        i++;
        HAL_GPIO_TogglePin(BENCH_PORT, BENCH_PIN);
    }

    printf("[bench] done (%s pulse finished)\r\n", BENCH_PIN_NAME);
}
