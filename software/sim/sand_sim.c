/**
 * @file      sand_sim.c
 * @brief     可移植“落沙”元胞自动机核心实现文件
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>按 LibDriver 编程范式补齐 Doxygen 注释
 * </table>
 */

/*
 * 逻辑与原 Components/Src/sandsim.cpp 逐一对应，抽象替换：
 *   class SandSim          -> struct sand_sim（不透明句柄）
 *   LED_NEIGHBORS          -> topo->neighbors（数据注入）
 *   SCAN_ORDER_GRAVITY_*   -> topo->scan[]（数据注入）
 *   _accel.readAx()/readAy()-> 外部注入 g_row/g_col
 *   _sand_now/_sand_prev   -> 动态分配的元胞缓冲
 *
 * 移植时顺带修复了原对角线分支未检查 main_neighbor == -1 的越界隐患
 * （见 sand_sim_step 内【移植修复】处注释）。
 */
#include "sand_sim.h"

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

/**
 * @defgroup sand_sim_private_driver sand sim private driver
 * @brief 文件内私有类型、辅助函数
 * @{
 */

/**
 * @brief  落沙模拟对象的实际定义（对外仅为不透明句柄 sand_sim_t）
 */
struct sand_sim {
    sand_topology_t topo;      /**< 元胞拓扑（按值拷贝，指针成员仍指向外部数据） */
    uint8_t         sand_num;  /**< 初始撒沙数 */
    uint8_t        *sand_now;  /**< 当前帧元胞缓冲（cell_count 字节） */
    uint8_t        *sand_prev; /**< 上一帧元胞备份（cell_count 字节） */
    uint16_t        random;    /**< LCG 随机数状态（初值 131） */
};

/**
 * @brief      线性同余伪随机数推进一次（与固件原实现逐位一致）
 * @param[in]  *state 指向 16 位随机数状态，原地更新
 * @return     新的随机数低 16 位
 * @note       公式为 (seed * 2944925833 + 12345) & 0xDEADBEEF，仅取低 16 位
 */
static uint16_t lcg_next(uint16_t *state) {
    uint32_t v = ((uint32_t)(*state) * 2944925833u + 12345u) & 0xDEADBEEFu;
    *state = (uint16_t)v;                          /* 截断为 16 位 */
    return *state;
}

/**
 * @brief      16 位绝对值
 * @param[in]  x 有符号 16 位整数
 * @return     |x|
 * @note       自行实现以避免依赖 libm/stdlib 的 abs 原型差异
 */
static int16_t s_abs(int16_t x) {
    return (x < 0) ? -x : x;
}

/**
 * @}
 */

/**
 * @addtogroup sand_sim_base_driver
 * @{
 */

/**
 * @brief        创建落沙模拟对象
 * @param[in]    *topo 指向元胞拓扑结构体（内部按值拷贝，但其指针成员须保持有效）
 * @param[in]    sand_num 初始撒沙的元胞数
 * @return       落沙对象指针
 *               - 非 NULL 创建成功
 *               - NULL 创建失败（入参非法或内存不足）
 * @note         对象使用完毕须调用 sand_sim_destroy 释放
 */
sand_sim_t *sand_sim_create(const sand_topology_t *topo, uint8_t sand_num) {
    sand_sim_t *s;
    uint8_t i;
    uint16_t n;

    /* 检查入参 */
    if (!topo || !topo->neighbors || topo->cell_count == 0) return NULL;   /* 参数无效返回空 */

    /* 分配句柄 */
    s = (sand_sim_t *)malloc(sizeof(*s));
    if (!s) return NULL;                                   /* 内存不足返回空 */

    s->topo     = *topo;                                   /* 拓扑按值拷贝 */
    s->sand_num = sand_num;
    s->random   = 131;                                     /* 原构造器初值 */

    /* 分配双缓冲 */
    n = topo->cell_count;
    s->sand_now  = (uint8_t *)malloc(n);
    s->sand_prev = (uint8_t *)malloc(n);
    if (!s->sand_now || !s->sand_prev) {
        /* 失败回滚 */
        free(s->sand_now); free(s->sand_prev); free(s);
        return NULL;
    }

    memset(s->sand_now, 0, n);
    memset(s->sand_prev, 0, n);

    /* 随机撒沙（原 init()）。1# 胶囊需跳过 0-5 的适配由适配层决定
       sand_num 的取值范围；此处不对索引做任何硬件假设。 */
    for (i = 0; i < sand_num; i++) {
        uint8_t idx;
        do {
            lcg_next(&s->random);
            idx = (uint8_t)(s->random % n);
        } while (s->sand_now[idx] != 0);                   /* 跳过已占用单元 */
        s->sand_now[idx] = 1;                              /* 置一粒沙 */
    }

    return s;                                              /* 成功返回句柄 */
}

/**
 * @brief      销毁落沙模拟对象并释放其占用的内存
 * @param[in]  *sim 指向落沙对象，允许为 NULL（此时直接返回）
 * @return     无
 * @note       不会释放 topo 中的数据，topo 由调用方自行管理
 */
void sand_sim_destroy(sand_sim_t *sim) {
    if (!sim) return;                                      /* 空指针直接返回 */
    free(sim->sand_now);
    free(sim->sand_prev);
    free(sim);
}

/**
 * @}
 */

/**
 * @addtogroup sand_sim_private_driver
 * @{
 */

/**
 * @brief      备份当前元胞缓冲到 prev 并清空当前缓冲
 * @param[in]  *s 指向落沙对象
 * @return     无
 * @note       每帧 step 开头调用，保证本帧只读上一帧结果（避免同帧相互影响）
 */
static void backup_sand_array(sand_sim_t *s) {
    uint16_t n = s->topo.cell_count;
    uint16_t i;
    for (i = 0; i < n; i++) {
        s->sand_prev[i] = s->sand_now[i];                  /* 备份上一帧 */
        s->sand_now[i]  = 0;                               /* 清空本帧 */
    }
}

/**
 * @}
 */

/**
 * @addtogroup sand_sim_base_driver
 * @{
 */

/**
 * @brief        推进一帧落沙模拟
 * @param[in]    *sim 指向落沙对象
 * @param[in]    g_row 重力的行分量（正值 = 向下）
 * @param[in]    g_col 重力的列分量（正值 = 向右）
 * @return       无
 * @note         分四步：备份缓冲 → 判定重力主方向并选扫描序 → 逐元胞下落/侧移 →
 *               落地时按 LCG 随机选择侧移方向；g_row/g_col 单位为加速度计原始 LSB
 */
void sand_sim_step(sand_sim_t *sim, int16_t g_row, int16_t g_col) {
    uint16_t n;
    const int8_t *nb;
    uint8_t *now;
    const uint8_t *scan_order;
    uint8_t g_dirs[3];
    int16_t abs_g_row, abs_g_col;
    bool is_diag, reverse;
    uint16_t i;

    /* 检查句柄 */
    if (!sim) return;                                      /* 空指针直接返回 */

    n  = sim->topo.cell_count;
    nb = sim->topo.neighbors;
    now = sim->sand_now;

    backup_sand_array(sim);                                /* 备份并清空 */

    abs_g_row = s_abs(g_row);
    abs_g_col = s_abs(g_col);

    /* 对角判定：|两分量之比| 落在 tan(22.5°)=0.414≈106/256 内 */
    is_diag = (abs_g_row * 256 >= abs_g_col * 106) &&
              (abs_g_col * 256 >= abs_g_row * 106);

    /* 选扫描序与候选下落方向：对角线取 3 个候选，非对角线取 2 个候选 */
    if (is_diag) {
        if (g_col >= 0 && g_row >= 0) {            /* I: 右下 */
            scan_order = sim->topo.scan[SCAN_DOWN_RIGHT];
            g_dirs[0] = NEIGHBOR_DOWN_RIGHT;
            g_dirs[1] = NEIGHBOR_DOWN;
            g_dirs[2] = NEIGHBOR_RIGHT;
        } else if (g_col < 0 && g_row >= 0) {      /* II: 左下 */
            scan_order = sim->topo.scan[SCAN_DOWN_LEFT];
            g_dirs[0] = NEIGHBOR_DOWN_LEFT;
            g_dirs[1] = NEIGHBOR_DOWN;
            g_dirs[2] = NEIGHBOR_LEFT;
        } else if (g_col < 0 && g_row < 0) {       /* III: 左上 */
            scan_order = sim->topo.scan[SCAN_UP_LEFT];
            g_dirs[0] = NEIGHBOR_UP_LEFT;
            g_dirs[1] = NEIGHBOR_UP;
            g_dirs[2] = NEIGHBOR_LEFT;
        } else {                                   /* IV: 右上 */
            scan_order = sim->topo.scan[SCAN_UP_RIGHT];
            g_dirs[0] = NEIGHBOR_UP_RIGHT;
            g_dirs[1] = NEIGHBOR_UP;
            g_dirs[2] = NEIGHBOR_RIGHT;
        }
        reverse = false;                                   /* 对角扫描序本身已按方向排好 */
    } else {
        if (s_abs(g_col) > s_abs(g_row)) {         /* 左右为主 */
            scan_order = sim->topo.scan[SCAN_RIGHT];
            g_dirs[0] = (g_col < 0) ? NEIGHBOR_LEFT : NEIGHBOR_RIGHT;
            g_dirs[1] = (g_row < 0) ? NEIGHBOR_UP : NEIGHBOR_DOWN;
            reverse = (g_col > 0);                         /* 向右时反向扫描，保证自底向上 */
        } else {                                   /* 上下为主 */
            scan_order = sim->topo.scan[SCAN_DOWN];
            g_dirs[0] = (g_row < 0) ? NEIGHBOR_UP : NEIGHBOR_DOWN;
            g_dirs[1] = (g_col < 0) ? NEIGHBOR_LEFT : NEIGHBOR_RIGHT;
            reverse = (g_row < 0);                         /* 向上时反向扫描 */
        }
    }

    /* 逐元胞处理：只读上一帧备份 sand_prev，结果写入 sand_now */
    for (i = 0; i < n; i++) {
        uint8_t current = reverse ? scan_order[n - 1 - i] : scan_order[i];
        uint8_t velocity = sim->sand_prev[current];
        if (velocity == 0) continue;                        /* 空单元跳过 */

        if (is_diag) {
            int8_t main_neighbor = nb[current * 8 + g_dirs[0]];

            /*
             * 【移植修复】原实现直接 `_sand_now[main_neighbor]`，
             * 当 main_neighbor == -1（墙）时越界读写。这里补上 >= 0 检查。
             */
            if (main_neighbor >= 0 && now[main_neighbor] == 0) {
                now[main_neighbor] = 1;                     /* 沿主方向下落 */
            } else {
                int8_t slide_a = nb[current * 8 + g_dirs[1]];
                int8_t slide_b = nb[current * 8 + g_dirs[2]];
                bool moved = false;

                /* 随机交换两个侧移候选，避免总偏向一侧 */
                lcg_next(&sim->random);
                if (sim->random & 1) { int8_t t = slide_a; slide_a = slide_b; slide_b = t; }

                if (slide_a >= 0 && now[slide_a] == 0) { now[slide_a] = 1; moved = true; }
                if (!moved && slide_b >= 0 && now[slide_b] == 0) { now[slide_b] = 1; moved = true; }
                if (!moved) now[current] = 1;               /* 都被堵住则原地不动 */
            }
        } else {
            int8_t main_neighbor = nb[current * 8 + g_dirs[0]];
            if (main_neighbor < 0) {
                now[current] = 1;                           /* 撞墙原地不动 */
                continue;
            }

            /* 尝试连续下落多步（速度加速） */
            int8_t fall_pos = current;
            uint8_t fall_steps = 0;
            uint8_t st;
            for (st = 0; st < velocity && st < 5; st++) {
                int8_t next = nb[fall_pos * 8 + g_dirs[0]];
                if (next < 0) break;                        /* 前方是墙，停止 */
                if (now[next] > 0) break;                   /* 前方有沙，停止 */
                fall_pos = next;
                fall_steps++;
            }

            if (fall_steps > 0) {
                /* 落地/加速：速度上限 5 */
                now[fall_pos] = (velocity >= 5) ? 5 : (velocity + 1);
                continue;
            }

            if (now[main_neighbor] == 0) {
                now[main_neighbor] = 1;                     /* 下方为空，直接落下 */
            } else {
                int8_t slide_a, slide_b;
                bool moved = false;

                /* 侧移方向与主下落方向垂直 */
                if (g_dirs[0] == NEIGHBOR_UP || g_dirs[0] == NEIGHBOR_DOWN) {
                    slide_a = nb[main_neighbor * 8 + NEIGHBOR_LEFT];
                    slide_b = nb[main_neighbor * 8 + NEIGHBOR_RIGHT];
                } else {
                    slide_a = nb[main_neighbor * 8 + NEIGHBOR_UP];
                    slide_b = nb[main_neighbor * 8 + NEIGHBOR_DOWN];
                }

                /* 随机交换侧移候选 */
                lcg_next(&sim->random);
                if (sim->random & 1) { int8_t t = slide_a; slide_a = slide_b; slide_b = t; }

                if (slide_a >= 0 && now[slide_a] == 0) { now[slide_a] = 1; moved = true; }
                if (!moved && slide_b >= 0 && now[slide_b] == 0) { now[slide_b] = 1; moved = true; }
                if (!moved) now[current] = 1;               /* 被堵则原地不动 */
            }
        }
    }
}

/**
 * @brief        读取元胞占用数组
 * @param[in]    *sim 指向落沙对象
 * @return       指向 cell_count 个 uint8_t 的数组首地址
 *               - 非 NULL 有效指针
 *               - NULL 入参非法
 * @note         0 = 空，1 = 静止沙，2..5 = 下落速度；有效期至下一次 sand_sim_step
 */
const uint8_t *sand_sim_cells(const sand_sim_t *sim) {
    return sim ? sim->sand_now : NULL;
}

/**
 * @brief        读取元胞总数
 * @param[in]    *sim 指向落沙对象
 * @return       元胞数
 *               - 0 当入参为 NULL 时
 *               - 其它值 元胞总数
 * @note         none
 */
uint8_t sand_sim_cell_count(const sand_sim_t *sim) {
    return sim ? (uint8_t)sim->topo.cell_count : 0;
}

/**
 * @}
 */
