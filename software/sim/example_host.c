/**
 * @file      example_host.c
 * @brief     可移植核心的宿主机自检/演示示例文件
 * @version   1.12.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>按 LibDriver 编程范式补齐 Doxygen 注释
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>P9 贪吃蛇自检（READY/吃食/环绕/自撞/平放/相位/重开全链路断言 + ASCII 帧）
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>P10 生命游戏自检（still life/振荡器/滑翔机/环面/墙邻域/灭绝与停滞重播）
 * <tr><td>2026/10/16  <td>1.3.0    <td>PixPill  <td>手势分工整改适配：蛇 T1/T8 改断言 STANDBY 待机屏 + snake_sim_start 开局链路
 * <tr><td>2026/10/17  <td>1.4.0    <td>PixPill  <td>P11/P12/P13：骰子自检（选面/翻面必变/定格/骰面布局）+ 方块自检（旋转/移动/软降/消行/堆顶/重开）+ 蛇分数躺平布局断言
 * <tr><td>2026/10/17  <td>1.5.0    <td>PixPill  <td>三轮整改回归：数字 col3/col4 不截断断言（PILL_DIGIT_W/H 笔误）+ 骰面 2×2 点阵（灯数=面值×4/点块完整）+ 方块 cell_map 压缩、消行后回 RUNNING、上倾沿旋转、平放不落
 * <tr><td>2026/10/18  <td>1.6.0    <td>PixPill  <td>骰面回归改为按用户确认的六面像素图逐点校验
 * <tr><td>2026/10/18  <td>1.7.0    <td>PixPill  <td>P13 蜡烛自检（稳燃质心/倾斜跟随/阵风激发归零/吹熄复燃/倒挂质心）
 * <tr><td>2026/10/18  <td>1.8.0    <td>PixPill  <td>蜡烛真机一轮反馈整改回归：T2/T5 断言反转为“倾斜/倒挂不改变火焰（方向固定）”，
 *                                                   配置对齐固件默认（gust_gain 96，删 lean_gain）
 * <tr><td>2026/10/18  <td>1.9.0    <td>PixPill  <td>蛇禁反向整改回归（T9：tick 内换轴连摆两转反向被拦不咬尾、隔步掉头仍合法）
 *                                                   + 蜡烛三轮参数恢复对齐（gust_gain 255、flicker 32）
 * <tr><td>2026/10/18  <td>1.10.0   <td>PixPill  <td>蜡烛竖直重力感应回归：T5 反转为“倒挂换向屏顶根部”（root_top/cy 断言），
 *                                                   新增 T6 回正切回屏底 + 死区带内（|gy|<LSB）保持原向
 * <tr><td>2026/10/19  <td>1.11.0   <td>PixPill  <td>方块级联消行修复回归（T9：消行后悬空格坠落补满新行 → 立即再
 *                                                   FLASH 级联、两次塌落共记 2 分，不等下一块锁定）
 * <tr><td>2026/10/19  <td>1.12.0   <td>PixPill  <td>T9 级联回归随悬空掉落取消退役（tetris 1.4.0 恢复原版消行：
 *                                                   删行即上方整体下移、悬空保持悬空，补行场景不复存在）
 * </table>
 */

/*
 * 编译（任意 C99 编译器均可）：
 *     cc -std=c99 -Wall -Wextra \
 *        liquid_sim.c sand_sim.c snake_sim.c dice_sim.c tetris_sim.c \
 *        life_sim.c candle_sim.c pill_geometry.c pill_digits.c inv_sqrt.c \
 *        example_host.c -o example_host -lm
 *
 * 作用：
 *   1) 证明算法核心已与 STM32/驱动解耦；
 *   2) 作为移植到新平台前的桌面验证与调参模板；
 *   3) 展示适配层如何注入重力、读取密度/元胞；
 *   4) 贪吃蛇全链路自检（脚本化操纵，退出码 0 = 通过）；
 *   5) 生命游戏全链路自检（经典图案回归 + 环面 + 自动重播）；
 *   6) 骰子/俄罗斯方块全链路自检（P11/P12）；
 *   7) 模拟蜡烛全链路自检（P13：Fire2012 热场的倾斜/阵风/吹熄复燃）。
 */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "liquid_sim.h"
#include "sand_sim.h"
#include "snake_sim.h"
#include "dice_sim.h"
#include "tetris_sim.h"
#include "life_sim.h"
#include "candle_sim.h"
#include "pill_geometry.h"
#include "pill_digits.h"
#include "pill_brightness.h"

/**
 * @defgroup example_host_example_driver example host example driver
 * @brief 宿主机自检示例（演示适配层如何驱动 portable 核心）
 * @{
 */

static int s_fail; /**< 自检失败累积标志（1 = 有断言失败） */

/**
 * @brief        断言辅助：失败时打印并置位 s_fail
 * @param[in]    cond 期望为真的条件
 * @param[in]    *msg 失败信息（UTF-8）
 * @return       无
 */
static void check(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        s_fail = 1;
    }
}

/**
 * @brief        把密度场映射为 ASCII 亮度并打印到终端
 * @param[in]    *sim 指向已创建的液体对象
 * @return       无
 * @note         掩码无效单元打印空格；密度按 0..255 线性映射到 " .:-=+*#%@"
 */
static void print_liquid(const liquid_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    float density[PILL_ROWS * PILL_COLS];
    int r, c;

    liquid_sim_get_density(sim, density);                    /* 读取密度场 */

    for (r = 0; r < PILL_ROWS; r++) {
        for (c = 0; c < PILL_COLS; c++) {
            float d = density[r * PILL_COLS + c];
            const char *ramp = " .:-=+*#%@";
            int idx = 0;
            if (g->mask[r * PILL_COLS + c] == 0) {
                putchar(' ');                                 /* 无效单元留空 */
                continue;
            }
            idx = (int)(d / 255.0f * 9.0f);                   /* 密度 → 字符档位 */
            if (idx < 0) idx = 0;
            if (idx > 9) idx = 9;
            putchar(ramp[idx]);
        }
        putchar('\n');
    }
    putchar('\n');
}

/**
 * @brief        把贪吃蛇帧缓冲打印为 ASCII（#=亮 .=灭 空格=墙）
 * @param[in]    *sim 指向已创建的贪吃蛇对象
 * @return       无
 * @note         cells 为行主序过掩码压缩，须与打印遍历同序还原（ADR-A2）
 */
static void print_snake(const snake_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    const uint8_t *cells = snake_sim_cells(sim);
    int r, c, n = 0;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c] == 0) {
                putchar(' ');
                continue;
            }
            putchar(cells[n] ? '#' : '.');
            n++;
        }
        putchar('\n');
    }
    putchar('\n');
}

/**
 * @brief        统计一帧亮灯数量
 * @param[in]    *sim 指向已创建的贪吃蛇对象
 * @return       亮灯数量
 */
static int snake_lit_count(const snake_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    const uint8_t *cells = snake_sim_cells(sim);
    int r, c, n = 0, lit = 0;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c] == 0) continue;
            if (cells[n]) lit++;
            n++;
        }
    }
    return lit;
}

/**
 * @brief        核对分数躺平布局（P13）：所有点亮格必须落在
 *               个位块（行 5..7）或十位块（行 10..12）且列 0..4
 * @param[in]    *sim 指向已创建的贪吃蛇对象
 * @return       1 布局合规；0 有越界亮灯
 */
static int snake_score_pos_ok(const snake_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    const uint8_t *cells = snake_sim_cells(sim);
    int r, c, n = 0, ok = 1;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c] == 0) continue;
            if (cells[n]) {
                int in_unit = (r >= 5 && r <= 7);
                int in_tens = (r >= 10 && r <= 12);
                if ((c > 4) || !(in_unit || in_tens)) ok = 0;
            }
            n++;
        }
    }
    return ok;
}

/**
 * @brief        场景坐标 → cells[] 压缩下标（按 mask 行主序跳过墙格）
 * @param[in]    *g 指向几何（mask）
 * @param[in]    r 屏行
 * @param[in]    c 屏列
 * @return       压缩下标；墙格或越界返回 -1
 */
static int pos2idx(const liquid_geometry_t *g, int r, int c) {
    int n = 0, rr, cc;

    if (r < 0 || r >= g->rows || c < 0 || c >= g->cols) return -1;
    for (rr = 0; rr <= r; rr++) {
        for (cc = 0; cc < g->cols; cc++) {
            if (g->mask[rr * g->cols + cc] == 0) continue;
            if (rr == r && cc == c) return n;
            n++;
        }
    }
    return -1;
}

/**
 * @brief        统计方块锁定块灯数（亮度恰为 63 的格；活动块 48 不计）
 * @param[in]    *sim 指向已创建的方块对象
 * @return       锁定格数量
 */
static int tetris_locked_count(const tetris_sim_t *sim) {
    const uint8_t *cells = tetris_sim_cells(sim);
    int i, n = 0;

    if (!cells) return 0;
    for (i = 0; i < 96; i++) {
        if (cells[i] == PILL_BRIGHTNESS_MAX) n++;
    }
    return n;
}

/**
 * @brief        推进 400ms（一个游戏节拍）并驱动一步
 * @param[in]    *sim 指向贪吃蛇对象
 * @param[in]    sx X 轴 LSB
 * @param[in]    sy Y 轴 LSB
 * @param[in]    *now 时间游标（步进后更新）
 * @return       无
 */
static void snake_tick(snake_sim_t *sim, int16_t sx, int16_t sy, uint32_t *now) {
    *now += 400u;
    snake_sim_step(sim, sx, sy, *now);
}

/**
 * @brief        脚本化操纵：把蛇头驱动到目标格（含"反向禁令"的脱困逻辑）
 * @param[in]    *sim 指向贪吃蛇对象
 * @param[in]    *now 时间游标
 * @param[in]    tr 目标行
 * @param[in]    tc 目标列
 * @return       0 到达；1 死亡或超步数
 * @note 禁止 180° 反向：同行要掉头时先出行一步，同列要反向时先横移一步
 */
static int snake_drive(snake_sim_t *sim, uint32_t *now, uint8_t tr, uint8_t tc) {
    int iter;

    for (iter = 0; iter < 400; iter++) {
        snake_info_t in;
        int16_t sx = 0, sy = 0;

        snake_sim_info(sim, &in);
        if (in.head_r == tr && in.head_c == tc) return 0;     /* 已到达 */
        if (in.state != SNAKE_STATE_RUNNING) return 1;        /* 脚本期间不应离开 RUNNING */

        if (in.head_r != tr) {                                /* 先对行 */
            uint8_t want = (tr > in.head_r) ? 1u : 0u;        /* DOWN/UP */
            if (want == (uint8_t)(in.dir ^ 1u)) {             /* 正处反向：先横移脱开 */
                sx = (tc >= in.head_c) ? 8000 : -8000;
            } else {
                sy = (tr > in.head_r) ? 8000 : -8000;
            }
        } else {                                              /* 再对列 */
            uint8_t want = (tc > in.head_c) ? 3u : 2u;        /* RIGHT/LEFT */
            if (want == (uint8_t)(in.dir ^ 1u)) {             /* 同行反向：先出行一步 */
                sy = (in.head_r < 14) ? 8000 : -8000;
            } else {
                sx = (tc > in.head_c) ? 8000 : -8000;
            }
        }
        snake_tick(sim, sx, sy, now);
    }
    return 1;                                                  /* 步数上限：视为失败 */
}

static const uint8_t CW_TB[4] = {3u, 2u, 0u, 1u};             /* 顺时针：上→右→下→左 */
static const uint8_t CCW_TB[4] = {1u, 0u, 3u, 2u};            /* 逆时针：上→左→下→右 */

/**
 * @brief        判定从 (r,c) 起、起始方向 d、转向 s(+1顺/-1逆) 的 2×2 闭合盒是否摆得下
 * @param[in]    *mask 场地掩码
 * @param[in]    rows 行数
 * @param[in]    cols 列数
 * @param[in]    r,c 盒起点（蛇头所在格）
 * @param[in]    d 起始方向（0上1下2左3右）
 * @param[in]    s +1 顺时针 / -1 逆时针
 * @return       1 三个中间格全部在场内且有效（且每步都是普通迈步，不会环绕）；0 否则
 */
static int box_fits(const uint8_t *mask, int rows, int cols,
                    int r, int c, int d, int s) {
    static const int dr[4] = {-1, 1, 0, 0};
    static const int dc[4] = {0, 0, -1, 1};
    int seq[4];
    int rr = r, cc = c, i;

    seq[0] = d;
    seq[1] = (s > 0) ? CW_TB[d] : CCW_TB[d];
    seq[2] = seq[0] ^ 1;                                      /* 反向 */
    seq[3] = seq[1] ^ 1;

    for (i = 0; i < 3; i++) {
        rr += dr[seq[i]];
        cc += dc[seq[i]];
        /* 用"不环绕的裸坐标"判定：越界或踩墙 = 实际会环绕 = 盒子摆不下 */
        if (rr < 0 || rr >= rows || cc < 0 || cc >= cols) return 0;
        if (mask[rr * cols + cc] == 0) return 0;
    }
    return 1;
}

/**
 * @brief        贪吃蛇全链路自检（P9）
 * @param      无
 * @return       0 通过；1 有断言失败
 * @note 脚本确定性：种子固定 + 时间步进固定 → 逐次运行结果一致
 */
static int snake_test(void) {
    static const int16_t TX[4] = {0, 0, -8000, 8000};         /* 方向 → 倾角（0上1下2左3右） */
    static const int16_t TY[4] = {-8000, 8000, 0, 0};
    const liquid_geometry_t *g = pill_liquid_geometry();
    snake_config_t cfg;
    snake_sim_t *sn;
    snake_info_t in;
    uint32_t now = 0;
    int iter;
    int d0, s, k;

    s_fail = 0;

    memset(&cfg, 0, sizeof(cfg));
    cfg.mask            = g->mask;
    cfg.rows            = (uint8_t)g->rows;
    cfg.cols            = (uint8_t)g->cols;
    cfg.tick_ms         = 400u;
    cfg.tick_min_ms     = 150u;
    cfg.tick_step_ms    = 30u;
    cfg.foods_per_level = 4u;
    cfg.tilt_lsb        = 4096;
    cfg.axis_ratio      = 3u;
    cfg.flat_lsb        = 2400;
    cfg.ready_ms        = 1000u;
    cfg.death_ms        = 600u;
    cfg.score_ms        = 2000u;
    cfg.food_blink_ms   = 250u;

    /* T1 创建 + 待机屏（静态起始蛇形）；轻摇开局 = start → READY */
    sn = snake_sim_create(&cfg, 0xC0DECAFEu);
    if (!sn) { fprintf(stderr, "FAIL: snake create failed\n"); return 1; }
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_STANDBY, "T1 create -> STANDBY 待机屏");
    check(in.length == 3 && in.score == 0, "T1 初始长3分0");
    check(snake_lit_count(sn) == 4, "T1 待机屏静态蛇形+食物=4灯");
    snake_sim_start(sn);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_READY, "T1 start -> READY");

    /* T2 READY 闪烁（150ms 半周）：+400 亮(身3+食1)=4，+800 灭(仅食)=1，+1200 出发 */
    snake_tick(sn, 8000, 0, &now);                            /* now=400  */
    check(snake_lit_count(sn) == 4, "T2 READY 闪烁亮半周=4灯");
    snake_tick(sn, 8000, 0, &now);                            /* now=800  */
    check(snake_lit_count(sn) == 1, "T2 READY 闪烁灭半周=1灯");
    snake_tick(sn, 8000, 0, &now);                            /* now=1200 */
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_RUNNING, "T2 1s 后自动出发");
    check(in.head_r == 9 && in.head_c == 2, "T2 蛇头起始(9,2)");
    check(in.length == 3 + in.score, "T2 长度=3+分数 不变量");

    /* T3 右倾直线 6 步：(9,3)(9,4)(9,5) 绕回 (9,0)(9,1)(9,2) —— 全环绕 */
    snake_tick(sn, 8000, 0, &now);                            /* 1: (9,3) */
    snake_tick(sn, 8000, 0, &now);
    snake_tick(sn, 8000, 0, &now);
    snake_sim_info(sn, &in);
    check(in.head_r == 9 && in.head_c == 5, "T3 直线到右缘(9,5)");
    snake_tick(sn, 8000, 0, &now);                            /* 4: wrap */
    snake_sim_info(sn, &in);
    check(in.head_r == 9 && in.head_c == 0, "T3 右缘绕回行首(9,0)");
    snake_tick(sn, 8000, 0, &now);
    snake_tick(sn, 8000, 0, &now);                            /* 6: back to (9,2) */
    snake_sim_info(sn, &in);
    check(in.head_r == 9 && in.head_c == 2, "T3 6 步回到(9,2)");
    check(in.length == 3 + in.score, "T3 长度不变量");

    /* T4 RUNNING 渲染：亮灯 = 身长 + 食物(闪烁偶半周亮) */
    check(snake_lit_count(sn) == (int)in.length + 1, "T4 RUNNING 亮灯=身长+食");
    printf("snake frame (running):\n");
    print_snake(sn);

    /* T5 平放暂停：|sx|+|sy| < 2400 冻结 */
    snake_tick(sn, 0, 0, &now);
    snake_tick(sn, 0, 0, &now);
    snake_tick(sn, 0, 0, &now);
    snake_sim_info(sn, &in);
    check(in.head_r == 9 && in.head_c == 2, "T5 平放不移动");
    check(in.state == SNAKE_STATE_RUNNING, "T5 平放保持 RUNNING");

    /* T6 吃食：脚本追食直到 2 分（长度 5，够自撞所需） */
    for (iter = 0; iter < 40; iter++) {
        snake_sim_info(sn, &in);
        if (in.score >= 2) break;
        check(snake_drive(sn, &now, in.food_r, in.food_c) == 0, "T6 追食路径可达");
    }
    snake_sim_info(sn, &in);
    check(in.score >= 2, "T6 吃到 ≥2 个食物");
    check(in.length == 3 + in.score, "T6 长度不变量");

    /* T7 自撞致死：就地选 2×2 闭合盒（顺/逆时针各试；中间格须有效且普通迈步不环绕）。
       蛇头 ≥5 节时闭合回起点那步必撞自身（起点格仍在身上且非尾）；四步内哪步撞死都算过 */
    snake_sim_info(sn, &in);
    d0 = (int)in.dir;
    if (box_fits(g->mask, (int)g->rows, (int)g->cols, (int)in.head_r, (int)in.head_c, d0, +1)) {
        s = 1;
    } else if (box_fits(g->mask, (int)g->rows, (int)g->cols, (int)in.head_r, (int)in.head_c, d0, -1)) {
        s = -1;
    } else {
        /* 朝向正对行缘（首步即环绕）摆不下：先脱困到全宽行区 (9,3)（rows2..15 满行，四朝向皆可摆） */
        check(snake_drive(sn, &now, 9, 3) == 0, "T7 角落脱困到(9,3)");
        snake_sim_info(sn, &in);
        d0 = (int)in.dir;
        s = box_fits(g->mask, (int)g->rows, (int)g->cols, (int)in.head_r, (int)in.head_c, d0, +1) ? +1 : -1;
    }
    {
        const uint8_t *tb = (s > 0) ? CW_TB : CCW_TB;
        uint8_t seq[4];
        int dead = 0;

        seq[0] = (uint8_t)d0;
        seq[1] = tb[seq[0]];                                  /* 顺/逆时针转 90° */
        seq[2] = (uint8_t)(seq[0] ^ 1u);                      /* 反向 */
        seq[3] = (uint8_t)(seq[1] ^ 1u);
        for (k = 0; k < 4 && !dead; k++) {
            snake_tick(sn, TX[seq[k]], TY[seq[k]], &now);
            snake_sim_info(sn, &in);
            if (in.state == SNAKE_STATE_DEAD) dead = 1;
        }
        check(dead, "T7 闭合矩形自撞死亡");
    }
    check(in.length == 3 + in.score, "T7 死亡时长度不变量");

    /* T8 相位推进：死亡动画 600ms → 分数 2s → 待机闪烁；轻摇重开 = start 直达 READY */
    now += 700u;
    snake_sim_step(sn, 0, 0, now);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_SCORE, "T8 死亡后进分数显示");
    check(snake_lit_count(sn) > 4, "T8 分数字阵点亮");
    check(snake_score_pos_ok(sn), "T8 分数躺平块内（行5-7/10-12 列0-4）");
    printf("snake frame (score):\n");
    print_snake(sn);
    now += 2100u;
    snake_sim_step(sn, 0, 0, now);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_IDLE, "T8 2s 后进待机");
    snake_sim_restart(sn);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_STANDBY, "T8 restart 进待机屏（进模式语义）");
    snake_sim_start(sn);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_READY, "T8 轻摇 start 直达 READY");
    check(in.length == 3 && in.score == 0, "T8 重开清零");
    now += 400u;
    snake_sim_step(sn, 8000, 0, now);
    check(snake_lit_count(sn) == 4, "T8 重开 READY 亮半周");

    /* T9 禁反向整改回归（真机反馈：前后来回倾斜致蛇死亡）：
       行进中一个 tick 内经“换轴连摆两转”把瞬时方向摆成 180°（右→下→左），
       旧护栏对照瞬时 dir 且两分支均构造不可达 = 死代码，会放过 → 下个 tick
       蛇头撞进自己的脖子（非尾蛇身格）咬尾死亡；新护栏对照上次实际移动方向
       move_dir 拦截 → 下个 tick 改走侧下不死，且先转过垂直方向后掉头仍合法 */
    snake_sim_restart(sn);
    snake_sim_start(sn);
    now += 1100u;                                   /* READY 1s 走完 → 出发 */
    snake_sim_step(sn, 8000, 0, now);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_RUNNING, "T9 重开 1s 出发");
    snake_tick(sn, 8000, 0, &now);                  /* 右行一步 (9,2)→(9,3) */
    snake_sim_info(sn, &in);
    check(in.head_r == 9 && in.head_c == 3, "T9 右行到(9,3)");

    /* 一个 tick 窗口内连摆三帧：下（合法换轴）→ 左（对右行 = 180° 反向，须拦） */
    now += 100u;
    snake_sim_step(sn, 0, 8000, now);               /* 帧1：dir → DOWN */
    now += 100u;
    snake_sim_step(sn, -8000, 0, now);              /* 帧2：dir 试图 → LEFT（反向）被拦 */
    now += 200u;
    snake_sim_step(sn, -8000, 0, now);              /* 满 400ms 节拍：步进 */
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_RUNNING, "T9 反向拦截不咬尾");
    check(in.head_r == 10 && in.head_c == 3, "T9 改走侧下 (10,3) 而非反向(9,2)");

    /* 掉头仍合法：先转过垂直方向（下→左一步），再左→上（与“下”已隔一步） */
    snake_tick(sn, -8000, 0, &now);
    snake_sim_info(sn, &in);
    check(in.state == SNAKE_STATE_RUNNING, "T9 转侧一步合法不死");
    snake_tick(sn, 0, -8000, &now);
    snake_sim_info(sn, &in);
    check(in.dir == 0u, "T9 隔步掉头（上）被接受");

    snake_sim_destroy(sn);

    if (!s_fail) {
        printf("snake self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief        清空盘面（把全部有效格置死；自检播种前调用）
 * @param[in]    *sim 指向生命游戏对象
 * @return       无
 */
static void life_clear(life_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    int r, c;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c]) {
                life_sim_set(sim, (uint8_t)r, (uint8_t)c, 0);
            }
        }
    }
}

/**
 * @brief        统计一帧亮灯数量（生命模式：亮 = 活细胞）
 * @param[in]    *sim 指向生命游戏对象
 * @return       亮灯数量
 */
static int life_lit_count(const life_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    const uint8_t *cells = life_sim_cells(sim);
    int r, c, n = 0, lit = 0;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c] == 0) continue;
            if (cells[n]) lit++;
            n++;
        }
    }
    return lit;
}

/**
 * @brief        把生命游戏帧缓冲打印为 ASCII（#=活 .=死 空格=墙）
 * @param[in]    *sim 指向生命游戏对象
 * @return       无
 */
static void print_life(const life_sim_t *sim) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    const uint8_t *cells = life_sim_cells(sim);
    int r, c, n = 0;

    for (r = 0; r < g->rows; r++) {
        for (c = 0; c < g->cols; c++) {
            if (g->mask[r * g->cols + c] == 0) {
                putchar(' ');
                continue;
            }
            putchar(cells[n] ? '#' : '.');
            n++;
        }
        putchar('\n');
    }
    putchar('\n');
}

/**
 * @brief        推进 500ms（一代）并驱动一步
 * @param[in]    *sim 指向生命游戏对象
 * @param[in]    *now 时间游标
 * @return       无
 */
static void life_tick(life_sim_t *sim, uint32_t *now) {
    *now += 500u;
    life_sim_step(sim, *now);
}

/**
 * @brief        生命游戏全链路自检（P10）
 * @param      无
 * @return       0 通过；1 有断言失败
 * @note stable_gens 用小值 4 缩短停滞重播等待；经典图案逐代断言
 */
static int life_test(void) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    life_config_t cfg;
    life_sim_t *lf;
    life_info_t in, in0;
    uint32_t now = 0;
    uint32_t gen0;
    int k;

    s_fail = 0;

    memset(&cfg, 0, sizeof(cfg));
    cfg.mask         = g->mask;
    cfg.rows         = (uint8_t)g->rows;
    cfg.cols         = (uint8_t)g->cols;
    cfg.gen_ms       = 500u;
    cfg.stable_gens  = 4u;      /* 自检用小值：缩短停滞重播等待 */
    cfg.seed_density = 40u;

    /* T1 创建 + 随机播种（先空跑一步消化首帧混熵，之后种的图案才不会被冲掉） */
    lf = life_sim_create(&cfg, 0x12345678u);
    if (!lf) { fprintf(stderr, "FAIL: life create failed\n"); return 1; }
    life_sim_step(lf, now);     /* now=0：混熵重播，无代推进 */
    life_sim_info(lf, &in);
    check(in.population >= 5 && in.population <= 90, "T1 播种密度合理");
    check(life_lit_count(lf) == (int)in.population, "T1 渲染=种群");
    gen0 = in.generation;

    /* T2 方块（still life）：3 代纹丝不动 */
    life_clear(lf);
    life_sim_set(lf, 5, 2, 1); life_sim_set(lf, 5, 3, 1);
    life_sim_set(lf, 6, 2, 1); life_sim_set(lf, 6, 3, 1);
    for (k = 0; k < 3; k++) life_tick(lf, &now);
    check(life_sim_get(lf, 5, 2) && life_sim_get(lf, 5, 3) &&
          life_sim_get(lf, 6, 2) && life_sim_get(lf, 6, 3), "T2 方块存活");
    life_sim_info(lf, &in);
    check(in.population == 4, "T2 方块种群 4");
    check(in.generation == gen0 + 3, "T2 代数 +3");
    check(in.reseed_count == 0, "T2 方块未被判停滞（3 代 < 4 阈值）");

    /* T3 闪烁器：period-2 振荡，不误判停滞 */
    life_clear(lf);
    life_sim_set(lf, 5, 1, 1); life_sim_set(lf, 5, 2, 1); life_sim_set(lf, 5, 3, 1);
    life_tick(lf, &now);
    check(life_sim_get(lf, 4, 2) && life_sim_get(lf, 5, 2) && life_sim_get(lf, 6, 2) &&
          !life_sim_get(lf, 5, 1) && !life_sim_get(lf, 5, 3), "T3 闪烁器第 1 代立");
    life_tick(lf, &now);
    check(life_sim_get(lf, 5, 1) && life_sim_get(lf, 5, 2) && life_sim_get(lf, 5, 3) &&
          !life_sim_get(lf, 4, 2) && !life_sim_get(lf, 6, 2), "T3 闪烁器第 2 代回");
    life_sim_info(lf, &in);
    check(in.population == 3 && in.reseed_count == 0, "T3 振荡器不误判停滞");

    /* T4 滑翔机：4 代平移 (+1,+1) */
    life_clear(lf);
    life_sim_set(lf, 5, 1, 1); life_sim_set(lf, 6, 2, 1);
    life_sim_set(lf, 7, 0, 1); life_sim_set(lf, 7, 1, 1); life_sim_set(lf, 7, 2, 1);
    for (k = 0; k < 4; k++) life_tick(lf, &now);
    check(life_sim_get(lf, 6, 2) && life_sim_get(lf, 7, 3) &&
          life_sim_get(lf, 8, 1) && life_sim_get(lf, 8, 2) && life_sim_get(lf, 8, 3),
          "T4 滑翔机平移");
    life_sim_info(lf, &in);
    check(in.population == 5, "T4 滑翔机种群 5");
    printf("life frame (glider):\n");
    print_life(lf);

    /* T5 环面：滑翔机穿右缘从左缘回现（列回绕） */
    life_clear(lf);
    life_sim_set(lf, 5, 4, 1); life_sim_set(lf, 6, 5, 1);
    life_sim_set(lf, 7, 3, 1); life_sim_set(lf, 7, 4, 1); life_sim_set(lf, 7, 5, 1);
    for (k = 0; k < 4; k++) life_tick(lf, &now);
    check(life_sim_get(lf, 6, 5) && life_sim_get(lf, 7, 0) &&
          life_sim_get(lf, 8, 4) && life_sim_get(lf, 8, 5) && life_sim_get(lf, 8, 0),
          "T5 列环绕回现");
    life_sim_info(lf, &in);
    check(in.population == 5, "T5 穿越后仍 5 细胞");

    /* T6 墙邻域：贴行 1-2 的方块照常存活；圆角角落跑 1 代不崩、边界收敛 */
    life_clear(lf);
    life_sim_set(lf, 1, 2, 1); life_sim_set(lf, 1, 3, 1);
    life_sim_set(lf, 2, 2, 1); life_sim_set(lf, 2, 3, 1);
    for (k = 0; k < 3; k++) life_tick(lf, &now);
    life_sim_info(lf, &in);
    check(in.population == 4 && life_sim_get(lf, 1, 2), "T6 墙邻方块存活");
    life_clear(lf);
    life_sim_set(lf, 0, 2, 1); life_sim_set(lf, 0, 3, 1);
    life_sim_set(lf, 1, 2, 1); life_sim_set(lf, 1, 3, 1);
    life_tick(lf, &now);
    life_sim_info(lf, &in);
    check(in.population >= 1 && in.population <= 8, "T6 圆角处演化有界不越界");
    check(life_lit_count(lf) == (int)in.population, "T6 渲染一致");

    /* T7 灭绝自动重播：清空后一代内换新种子 */
    life_clear(lf);
    life_sim_info(lf, &in0);
    life_tick(lf, &now);
    life_sim_info(lf, &in);
    check(in.reseed_count == (uint16_t)(in0.reseed_count + 1), "T7 灭绝触发重播");
    check(in.population >= 5, "T7 重播后有种群");

    /* T8 停滞自动重播：方块卡 stable_gens=4 代后换种子 */
    life_clear(lf);
    life_sim_set(lf, 5, 2, 1); life_sim_set(lf, 5, 3, 1);
    life_sim_set(lf, 6, 2, 1); life_sim_set(lf, 6, 3, 1);
    life_sim_info(lf, &in0);
    for (k = 0; k < 4; k++) life_tick(lf, &now);
    life_sim_info(lf, &in);
    check(in.reseed_count == (uint16_t)(in0.reseed_count + 1), "T8 停滞触发重播");
    check(in.population >= 5, "T8 重播后有随机种群");

    life_sim_destroy(lf);

    if (!s_fail) {
        printf("life self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief        躺平分数数字渲染自检（P13，pill_digits）
 * @param        无
 * @return       断言失败累积标志（0 = 通过）
 */
static int digits_test(void) {
    uint8_t cells[96];
    int i, ok = 1;

    s_fail = 0;

    /* 分数 19：个位 9 在行 5..7、十位 1 在行 10..12，均列 0..4 */
    memset(cells, 0, sizeof(cells));
    pill_digits_score_draw(cells, 6, 19, NULL);
    /* 个位 '9' 字顶行 font=111 → 列 0 行 5/6/7 三灯全亮（字顶→col0，横持朝上） */
    check(cells[5 * 6 + 0] == PILL_BRIGHTNESS_MAX &&
          cells[6 * 6 + 0] == PILL_BRIGHTNESS_MAX &&
          cells[7 * 6 + 0] == PILL_BRIGHTNESS_MAX,
          "G1 个位块字顶行(col0)");
    /* 十位 '1' 字顶行 font=010 → 仅列 0 行 11 亮；行 10/12 列 0 灭 */
    check(cells[10 * 6 + 0] == 0 && cells[11 * 6 + 0] == PILL_BRIGHTNESS_MAX &&
          cells[12 * 6 + 0] == 0,
          "G1 十位块字顶行偏移");
    for (i = 0; i < 96; i++) {
        int r = i / 6, c = i % 6;
        int in_unit = (r >= 5 && r <= 7), in_tens = (r >= 10 && r <= 12);
        if (cells[i] && ((!in_unit && !in_tens) || c > 4)) ok = 0; /* 越界亮灯 */
        if ((r == 8 || r == 9) && cells[i]) ok = 0;                /* 两数间隔 2 行须全灭 */
    }
    check(ok, "G1 亮灯仅在躺平块内且间隔行 8-9 全灭");

    /* G2 防截断回归：字形 5 列（字形 5 行）必须全画 —— col3/col4 有点
     * （P13 笔误 PILL_DIGIT_H/W 上限时 col3/4 恒灭，2026-10-17 修复） */
    check(cells[5 * 6 + 4] == PILL_BRIGHTNESS_MAX &&
          cells[6 * 6 + 4] == PILL_BRIGHTNESS_MAX &&
          cells[7 * 6 + 4] == PILL_BRIGHTNESS_MAX,
          "G2 个位块 col4 三灯（字形第 5 行不被截断）");
    check(cells[5 * 6 + 3] == PILL_BRIGHTNESS_MAX &&
          cells[6 * 6 + 3] == 0 && cells[7 * 6 + 3] == 0,
          "G2 个位块 col3 仅行 5（字形第 4 行）");
    check(cells[10 * 6 + 4] == PILL_BRIGHTNESS_MAX &&
          cells[11 * 6 + 4] == PILL_BRIGHTNESS_MAX &&
          cells[12 * 6 + 4] == PILL_BRIGHTNESS_MAX,
          "G2 十位块 col4 三灯（'1' 字底行 font=111）");

    /* 饱和：250 与 99 渲染一致 */
    {
        uint8_t a[96], b[96];

        memset(a, 0, sizeof(a));
        memset(b, 0, sizeof(b));
        pill_digits_score_draw(a, 6, 250, NULL);
        pill_digits_score_draw(b, 6, 99, NULL);
        check(memcmp(a, b, sizeof(a)) == 0, "G1 ≥100 饱和显示 99");
    }

    if (!s_fail) {
        printf("pill_digits self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief        骰子全链路自检（P11：进模式选面/翻面必变/到时定格/restart 重选）
 * @param        无
 * @return       退出码（0 = 通过；1 = 创建失败）
 */
static int dice_test(void) {
    dice_config_t cfg;
    dice_sim_t *dc;
    dice_info_t di;
    uint32_t now = 1000;
    const uint8_t *cells;
    int i, lit = 0, ok = 1;
    uint8_t prev;

    s_fail = 0;
    memset(&cfg, 0, sizeof(cfg));
    cfg.roll_ms = 100; /* 自检用小参数：100ms 翻面 / 每面 20ms */
    cfg.face_ms = 20;
    cfg.cell_map = pill_cell_map(); /* 与固件同路径：18×6 → 96 压缩映射 */

    dc = dice_sim_create(&cfg, 0xD1CECAFEu);
    if (!dc) { fprintf(stderr, "dice create failed\n"); return 1; }

    /* D1 进模式语义：首帧以新熵选一面（面值 1..6，未在翻面） */
    dice_sim_step(dc, now);
    dice_sim_info(dc, &di);
    check(di.face >= 1 && di.face <= 6, "D1 首帧面值 1..6");
    check(di.rolling == 0, "D1 首帧未在翻面");

    /* D2 骰面渲染：核对确认的 8×6 六面图案，灯数 = 面值×4 */
    cells = dice_sim_cells(dc);
    {
        const liquid_geometry_t *g = pill_liquid_geometry();
        static const uint8_t face_rows[6][8] = {
            {0x00, 0x00, 0x00, 0x0C, 0x0C, 0x00, 0x00, 0x00},
            {0x00, 0x00, 0x03, 0x03, 0x30, 0x30, 0x00, 0x00},
            {0x03, 0x03, 0x00, 0x0C, 0x0C, 0x00, 0x30, 0x30},
            {0x00, 0x33, 0x33, 0x00, 0x00, 0x33, 0x33, 0x00},
            {0x00, 0x33, 0x33, 0x0C, 0x0C, 0x33, 0x33, 0x00},
            {0x33, 0x33, 0x00, 0x33, 0x33, 0x00, 0x33, 0x33}
        };
        int n = 0, r, c, layout_ok = 1;

        lit = 0;
        ok = 1;
        for (i = 0; i < g->rows; i++) {
            int cc;
            for (cc = 0; cc < g->cols; cc++) {
                if (g->mask[i * g->cols + cc] == 0) continue;
                if (cells[n]) { lit++; if (i < 5 || i > 12) ok = 0; }
                n++;
            }
        }
        check(ok, "D2 骰面限制在行 5-12（居中，上下各 5 行边距）");
        check(lit == 4 * di.face, "D2 灯数 = 面值×4（2×2 点阵无外框）");
        for (r = 0; r < 8; r++) {
            for (c = 0; c < 6; c++) {
                int idx = pos2idx(g, 5 + r, c);
                int actual = (idx >= 0) ? (cells[idx] != 0) : 0;
                int expected = (face_rows[di.face - 1][r] & (1u << (5 - c))) != 0;

                if (actual != expected) {
                    layout_ok = 0;
                }
            }
        }
        check(layout_ok, "D2 骰面布局与字符预览一致");
    }

    /* D3 掷骰：进入翻面态；每次换面必不同；到 roll_ms 定格 */
    dice_sim_roll(dc);
    dice_sim_info(dc, &di);
    check(di.rolling == 1, "D3 roll 进入翻面态");
    prev = di.face;
    for (i = 0; i < 5; i++) {           /* 20ms×5 = 100ms = roll_ms */
        now += 20;
        dice_sim_step(dc, now);
        dice_sim_info(dc, &di);
        if (di.rolling) {
            check(di.face >= 1 && di.face <= 6, "D3 翻面值域 1..6");
            check(di.face != prev, "D3 每次换面必不同");
            prev = di.face;
        }
    }
    check(di.rolling == 0, "D3 到时定格");
    prev = di.face;              /* 末帧换面与定格同帧发生，以定格面为基准 */

    /* D4 定格保持：后续 step 不再换面 */
    now += 100;
    dice_sim_step(dc, now);
    dice_sim_info(dc, &di);
    check(di.face == prev, "D4 定格末面保持");

    /* D5 restart 重选面（进模式语义） */
    dice_sim_restart(dc);
    dice_sim_step(dc, now + 20);
    dice_sim_info(dc, &di);
    check(di.face >= 1 && di.face <= 6 && di.rolling == 0, "D5 restart 后重选面");

    dice_sim_destroy(dc);
    if (!s_fail) {
        printf("dice self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief        俄罗斯方块全链路自检（P12 + 三轮整改：STANDBY/READY 旋转与预操纵/
 *               移动与墙挡/软降锁定/消行塌落后 READY/堆顶分数/重开清零/
 *               上倾旋转冷却/平放无自动重力；1.4.0 原版消行=悬空保持悬空）
 * @param        无
 * @return       退出码（0 = 通过；1 = 创建失败）
 */
static int tetris_test(void) {
    tetris_config_t cfg;
    tetris_sim_t *t;
    tetris_info_t ti;
    uint32_t now = 0;
    int i;
    int px0;

    s_fail = 0;
    memset(&cfg, 0, sizeof(cfg));
    /* 三轮整改：删自动重力参数（cfg 内已无 drop_* 字段） */
    cfg.soft_ms      = 20;
    cfg.move_ms      = 30;
    cfg.tilt_lsb     = 4096;
    cfg.axis_ratio   = 3;
    cfg.ready_ms     = 50;
    cfg.flash_ms     = 40;
    cfg.score_ms     = 80;
    cfg.blink_ms     = 20;
    cfg.cell_map     = pill_cell_map(); /* 与固件同路径：18×6 → 96 压缩映射 */

    t = tetris_sim_create(&cfg, 0x7E7B0A5u);
    if (!t) { fprintf(stderr, "tetris create failed\n"); return 1; }

    /* T1 进模式 = STANDBY 待机屏（空场地 + 静止预览块） */
    tetris_sim_step(t, 0, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_STANDBY, "T1 进模式落 STANDBY");
    check(tetris_locked_count(t) == 4, "T1 待机屏预览块 = 4 灯");

    /* T2 start → READY；出生位旋转 4 圈回原态；READY 可预操纵；到时进 RUNNING */
    tetris_sim_start(t);
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_READY && ti.py == 0, "T2 start 进 READY 出生位");
    {
        uint8_t p0 = ti.prot;

        tetris_sim_rotate(t);
        tetris_sim_info(t, &ti);
        check(ti.prot == (uint8_t)((p0 + 1u) & 3u), "T2 出生位顺时针旋转");
        tetris_sim_rotate(t);
        tetris_sim_rotate(t);
        tetris_sim_rotate(t);
        tetris_sim_info(t, &ti);
        check(ti.prot == p0, "T2 旋转 4 圈回原态");
    }
    px0 = ti.px;
    now += 10;
    tetris_sim_step(t, 8000, 0, now); /* 右倾预操纵 */
    tetris_sim_info(t, &ti);
    check(ti.px == px0 + 1, "T2 READY 可预操纵右移");
    now += 60;                        /* > ready_ms(50) */
    tetris_sim_step(t, 0, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_RUNNING, "T2 到时进 RUNNING");

    /* T3 左移一格；连续左移到墙不越界 */
    px0 = ti.px;
    now += 10;
    tetris_sim_step(t, -8000, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.px == px0 - 1, "T3 左移一格");
    for (i = 0; i < 8; i++) {
        now += 30; /* move_ms 连发 */
        tetris_sim_step(t, -8000, 0, now);
    }
    tetris_sim_info(t, &ti);
    check(ti.px >= 0, "T3 左墙挡不越界");

    /* T4 软降触底锁定（锁定块 4+ 灯，活动块 48 不计） */
    for (i = 0; i < 20; i++) {
        now += 20;
        tetris_sim_step(t, 0, 8000, now);
    }
    check(tetris_locked_count(t) >= 4, "T4 软降落地锁定");

    /* T5 消行：底行预填满 → 落地扫出 → FLASH 闪烁 → 塌落记 1 分并 READY */
    tetris_sim_restart(t);
    tetris_sim_start(t);
    tetris_sim_debug_fill(t, 13, 0x3F); /* start 之后填（start 内部 restart 会清场） */
    now += 60;
    tetris_sim_step(t, 0, 0, now);      /* READY → RUNNING */
    for (i = 0; i < 40; i++) {
        now += 20;
        tetris_sim_step(t, 0, 8000, now);
        tetris_sim_info(t, &ti);
        if (ti.state == TETRIS_STATE_FLASH) break;
    }
    check(ti.state == TETRIS_STATE_FLASH, "T5 落地扫出满行进闪烁");
    check(ti.lines == 0, "T5 塌落前未记分");
    now += 40; /* flash_ms */
    tetris_sim_step(t, 0, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.lines == 1 && ti.level == 0, "T5 塌落后记 1 分");
    check(ti.state == TETRIS_STATE_READY, "T5 消行后新块进入 READY 准备");
    for (i = 0; i < 5; i++) {
        now += 20;
        tetris_sim_step(t, 0, 0, now);
    }
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_RUNNING && ti.lines == 1,
          "T5 READY 结束后恢复对局且不重复塌落");

    /* T6 堆顶：行 1 预填非满行堵死出生区 → 落地锁定后出块受挡 → SCORE → IDLE → 重开 */
    tetris_sim_restart(t);
    tetris_sim_start(t);
    tetris_sim_debug_fill(t, 1, 0x3E);  /* 行 1 col1..5（非满行，避过消行扫描） */
    now += 60;
    tetris_sim_step(t, 0, 0, now);      /* READY → RUNNING */
    for (i = 0; i < 30; i++) {          /* 软降直到锁定后出块受挡（I 块需多步落底） */
        now += 20;
        tetris_sim_step(t, 0, 8000, now);
        tetris_sim_info(t, &ti);
        if (ti.state == TETRIS_STATE_SCORE) break;
    }
    check(ti.state == TETRIS_STATE_SCORE, "T6 堆顶进分数");
    check(ti.lines == 0, "T6 堆顶不误记分");
    now += 90; /* score_ms */
    tetris_sim_step(t, 0, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_IDLE, "T6 到时进 IDLE");
    tetris_sim_start(t);                /* 轻摇重开链路（pill_sim 分发 start） */
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_READY && ti.lines == 0, "T6 start 重开清零进 READY");

    /* T7 上倾沿旋转并冷却限速（保持不连转） */
    now += 60; /* > ready_ms(50) → RUNNING */
    tetris_sim_step(t, 0, 0, now);
    tetris_sim_info(t, &ti);
    check(ti.state == TETRIS_STATE_RUNNING, "T7 进 RUNNING");
    {
        uint8_t p0 = ti.prot;

        now += 20;
        tetris_sim_step(t, 0, -8000, now); /* 上倾沿 → 转一格 */
        tetris_sim_info(t, &ti);
        check(ti.prot == (uint8_t)((p0 + 1u) & 3u), "T7 上倾旋转 90°");
        now += 20;
        tetris_sim_step(t, 0, -8000, now); /* 保持上倾 → 不连转 */
        tetris_sim_info(t, &ti);
        check(ti.prot == (uint8_t)((p0 + 1u) & 3u), "T7 保持不连转");
        now += 20;
        tetris_sim_step(t, 0, 0, now);     /* 回平复位方向 */
        now += 480;                       /* 满足 rotate_ms 冷却 */
        tetris_sim_step(t, 0, -8000, now); /* 再次上倾沿 → 再转一格 */
        tetris_sim_info(t, &ti);
        check(ti.prot == (uint8_t)((p0 + 2u) & 3u), "T7 换向后可再转");
    }

    /* T8 平放静止（三轮定稿：删自动重力 —— 下倾软降是唯一落格动力，降难度） */
    {
        int8_t y0 = ti.py;

        for (i = 0; i < 50; i++) { /* 1s 平放 */
            now += 20;
            tetris_sim_step(t, 0, 0, now);
        }
        tetris_sim_info(t, &ti);
        check(ti.state == TETRIS_STATE_RUNNING && ti.py == y0,
              "T8 平放 1s 方块不落（无自动重力）");
        check(tetris_locked_count(t) == 0, "T8 未发生锁定");
    }

    /* T9 级联回归已退役（1.12.0）：tetris 1.4.0 取消悬空掉落恢复原版消行
     * （删行即上方整体下移、悬空块保持悬空），补满新行的级联场景不复存在 */

    tetris_sim_destroy(t);
    if (!s_fail) {
        printf("tetris self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief        模拟蜡烛全链路自检（P13，Fire2012 热场）
 * @param      无
 * @return       0 通过；1 有断言失败
 * @note sparking 自检用高值 200（断言窗口内必有火花）；固件默认值见 pill_config.h
 */
static int candle_test(void) {
    const liquid_geometry_t *g = pill_liquid_geometry();
    candle_config_t cfg;
    candle_sim_t *cd;
    candle_info_t in;
    uint32_t now = 0;
    uint16_t cx_right;
    uint16_t i;
    uint16_t lit_cells;
    const uint8_t *cells;
    int k;

    s_fail = 0;

    memset(&cfg, 0, sizeof(cfg));
    cfg.mask       = g->mask;
    cfg.rows       = (uint8_t)g->rows;
    cfg.cols       = (uint8_t)g->cols;
    cfg.tick_ms    = 40u;
    cfg.cooling    = 34u;
    cfg.sparking   = 200u;   /* 自检专用高值：断言窗口内必有火花（防 1% 级概率空窗） */
    cfg.gust_gain  = 255u;   /* 对齐固件默认 PILL_CANDLE_GUST_GAIN（三轮恢复原始值） */
    cfg.gust_decay = 10u;
    cfg.flicker    = 32u;    /* 对齐固件默认 PILL_CANDLE_FLICKER（三轮恢复原始值） */
    cfg.blow_ms    = 400u;
    cfg.relight_ms = 300u;
    cfg.orient_lsb = 0.30f; /* 对齐固件默认 PILL_CANDLE_ORIENT_LSB（竖直换向死区） */

    cd = candle_sim_create(&cfg, 0xC0FFEE11u);
    if (!cd) { fprintf(stderr, "FAIL: candle create failed\n"); return 1; }

    /* T1 正立 2s：稳燃、质心偏下（热源底边）、横向居中、无越界亮点 */
    for (k = 0; k < 100; k++) { now += 20; candle_sim_step(cd, 0.0f, 1.0f, now); }
    candle_sim_info(cd, &in);
    cells = candle_sim_cells(cd);
    lit_cells = 0u;
    for (i = 0u; i < PILL_LED_COUNT; i++) {
        if (cells[i] > PILL_BRIGHTNESS_MAX) s_fail = 1;
        if (cells[i] != 0u) lit_cells++;
    }
    check(lit_cells == in.lit_count, "T1 蜡烛 0..63 亮度等级与亮灯数一致");
    check(in.state == CANDLE_STATE_LIT && in.level == 255, "T1 稳燃状态");
    check(in.ticks >= 40u, "T1 2s 内热传播 tick 推进（40ms 节拍）");
    check(in.heat_max >= 64, "T1 火焰热量充足");
    check(in.lit_count >= 16 && in.lit_count <= 96, "T1 火焰覆盖格数合理（≤96 不越掩码）");
    check(in.cx_q8 >= 1u * 256u && in.cx_q8 <= 4u * 256u, "T1 质心横向居中");
    check(in.cy_q8 >= 9u * 256u, "T1 质心偏下（热源在底边）");

    /* T2 倾斜不改变火焰（1.1.0 定稿：方向固定，不随重力倾斜；各沉降 2s） */
    for (k = 0; k < 100; k++) { now += 20; candle_sim_step(cd, 0.7f, 0.7f, now); }
    candle_sim_info(cd, &in);
    check(in.heat_max >= 64, "T2 右倾仍燃烧");
    check(in.cx_q8 >= 1u * 256u && in.cx_q8 <= 4u * 256u, "T2 右倾质心不横向漂移");
    check(in.cy_q8 >= 9u * 256u, "T2 右倾火焰仍从屏底长出");
    cx_right = in.cx_q8;
    for (k = 0; k < 100; k++) { now += 20; candle_sim_step(cd, -0.7f, 0.7f, now); }
    candle_sim_info(cd, &in);
    check(in.heat_max >= 64, "T2 左倾仍燃烧");
    check(in.cx_q8 >= 1u * 256u && in.cx_q8 <= 4u * 256u, "T2 左倾质心不横向漂移");
    check(cx_right + 256u >= in.cx_q8 && in.cx_q8 + 256u >= cx_right,
          "T2 左右倾斜质心差 <1 列（不随倾斜变形）");

    /* T3 阵风：快速振荡激发阵风 → 静置 2.4s 衰减归零 */
    for (k = 0; k < 25; k++) { now += 20; candle_sim_step(cd, (k & 1) ? 1.0f : -1.0f, 0.0f, now); }
    candle_sim_info(cd, &in);
    check(in.gust >= 64, "T3 振荡激发阵风");
    for (k = 0; k < 120; k++) { now += 20; candle_sim_step(cd, 0.0f, 1.0f, now); }
    candle_sim_info(cd, &in);
    check(in.gust == 0, "T3 静置后阵风归零（停摇回稳）");

    /* T4 轻摇吹熄 → 再轻摇复燃（用户定稿手势语义） */
    candle_sim_app(cd);
    candle_sim_info(cd, &in);
    check(in.state == CANDLE_STATE_EXTINGUISH && in.blow_count == 1, "T4 吹熄进入淡出");
    for (k = 0; k < 30; k++) { now += 20; candle_sim_step(cd, 0.0f, 1.0f, now); } /* 600ms > blow_ms */
    candle_sim_info(cd, &in);
    check(in.state == CANDLE_STATE_OUT, "T4 600ms 后熄灭");
    check(in.heat_max == 0 && in.lit_count == 0, "T4 熄灭全黑");
    candle_sim_app(cd);
    candle_sim_info(cd, &in);
    check(in.state == CANDLE_STATE_LIT && in.blow_count == 1 && in.light_count == 1,
          "T4 复燃进入燃烧态，吹熄/复燃计数各一");
    for (k = 0; k < 25; k++) { now += 20; candle_sim_step(cd, 0.0f, 1.0f, now); } /* 500ms > relight_ms */
    candle_sim_info(cd, &in);
    check(in.state == CANDLE_STATE_LIT && in.level == 255, "T4 复燃回到稳燃");
    check(in.heat_max >= 64, "T4 复燃后火焰回来");

    /* T5 倒挂换向（1.3.0：只感应竖直重力 —— 死区外倒挂 → 火焰改从屏顶根部长出） */
    for (k = 0; k < 100; k++) { now += 20; candle_sim_step(cd, 0.0f, -1.0f, now); }
    candle_sim_info(cd, &in);
    check(in.heat_max >= 64, "T5 倒挂仍燃烧");
    check(in.root_top == 1u, "T5 倒挂（gy<−LSB）切换屏顶根部");
    check(in.cy_q8 <= 8u * 256u, "T5 倒挂火焰从屏顶长出（质心上半部）");
    check(in.cx_q8 >= 1u * 256u && in.cx_q8 <= 4u * 256u, "T5 倒挂质心居中");

    /* T6 回正切回屏底 + 死区带内保持（1.3.0：横持/微倾 |gy|<LSB 不抖动） */
    for (k = 0; k < 100; k++) { now += 20; candle_sim_step(cd, 0.0f, 1.0f, now); }
    candle_sim_info(cd, &in);
    check(in.root_top == 0u, "T6 回正（gy>+LSB）切回屏底根部");
    check(in.cy_q8 >= 9u * 256u, "T6 回正火焰从屏底长出");
    for (k = 0; k < 50; k++) { now += 20; candle_sim_step(cd, 0.0f, -0.1f, now); } /* 1s 带内负向 */
    candle_sim_info(cd, &in);
    check(in.root_top == 0u, "T6 死区带内（|gy|<LSB）保持原向不换向");
    check(in.cy_q8 >= 9u * 256u, "T6 带内火焰仍从屏底长出");

    candle_sim_destroy(cd);
    candle_sim_destroy(NULL); /* 幂等：NULL 直接返回 */
    if (!s_fail) {
        printf("candle self-test OK\n");
    }
    return s_fail;
}

/**
 * @brief      宿主机自检入口
 * @param      无
 * @return     退出码
 *             - 0 全部流程正常（自检通过）
 *             - 1 创建模拟对象/构建拓扑/贪吃蛇断言失败
 * @note       无硬件依赖；退出码非 0 即视为失败
 */
int main(void) {
    liquid_config_t lcfg;
    sand_topology_t *topo;
    liquid_sim_t *liq;
    sand_sim_t *sand;
    int frame;

    /* --- 液体 --- */
    lcfg.params       = liquid_params_default();
    lcfg.geom         = pill_liquid_geometry();
    lcfg.particle_num = 16;

    liq = liquid_sim_create(&lcfg);
    if (!liq) { fprintf(stderr, "liquid create failed\n"); return 1; }   /* 创建失败返回 */

    /* --- 沙 --- */
    topo = pill_sand_topology_build();
    if (!topo) { fprintf(stderr, "topology build failed\n"); return 1; } /* 构建失败返回 */
    sand = sand_sim_create(topo, 32);
    if (!sand) { fprintf(stderr, "sand create failed\n"); return 1; }    /* 创建失败返回 */

    printf("liquid particles: %u, sand cells: %u\n\n",
           liquid_sim_particle_count(liq), sand_sim_cell_count(sand));

    /* 旋转重力：模拟把设备绕各方向倾斜 */
    for (frame = 0; frame < 120; frame++) {
        float ang = (float)frame * 0.05f;
        float gx = 1.4f * (float)cos(ang);   /* 含 gravity_scale */
        float gy = 1.4f * (float)sin(ang);

        liquid_sim_step(liq, gx, gy);                          /* 推进液体一帧 */

        /* 沙模拟用 LSB 量级的重力分量（BMA530 2G 满量程 ±16384） */
        int16_t g_row = (int16_t)(sin(ang) * 12000);
        int16_t g_col = (int16_t)(cos(ang) * 12000);
        sand_sim_step(sand, g_row, g_col);                     /* 推进落沙一帧 */

        if (frame % 15 == 0) {
            printf("frame %d  gravity(%+.2f,%+.2f)\n", frame, gx, gy);
            print_liquid(liq);                                 /* 打印一帧 ASCII 图 */
        }
    }

    /* 逆序释放资源 */
    sand_sim_destroy(sand);
    pill_sand_topology_free(topo);
    liquid_sim_destroy(liq);

    /* --- 贪吃蛇全链路自检（P9） --- */
    if (snake_test() != 0) {
        return 1;
    }

    /* --- 生命游戏全链路自检（P10） --- */
    if (life_test() != 0) {
        return 1;
    }

    /* --- 躺平分数数字渲染自检（P13） --- */
    if (digits_test() != 0) {
        return 1;
    }

    /* --- 骰子全链路自检（P11） --- */
    if (dice_test() != 0) {
        return 1;
    }

    /* --- 俄罗斯方块全链路自检（P12） --- */
    if (tetris_test() != 0) {
        return 1;
    }

    /* --- 模拟蜡烛全链路自检（P13） --- */
    if (candle_test() != 0) {
        return 1;
    }

    printf("OK — portable core runs on host without hardware.\n");
    return 0;                                                  /* 成功返回 0 */
}

/**
 * @}
 */
