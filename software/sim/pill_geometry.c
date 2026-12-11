/**
 * @file      pill_geometry.c
 * @brief     胶囊（PixPill）显示几何/拓扑数据模块实现文件
 * @version   1.1.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>按 LibDriver 编程范式补齐 Doxygen 注释
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>新增 pill_cell_map()：mask → 96 压缩下标共享映射（懒构建一次）
 * </table>
 */

/*
 * 数据源（与固件完全一致）：
 *   mask   = LIQUID_LED_MASK（000# 胶囊，18×6）
 *   row[]/col[] = LIQUID_LED_ROW / LIQUID_LED_COL（96 项）
 *
 * 派生规则（经与原 pixpill_neighbors_table.h 逐项核对）：
 *   邻接表 neighbors[i][k]：8 邻域 (dr,dc) 映射
 *       UP=(-1,0) UR=(-1,+1) RIGHT=(0,+1) DR=(+1,+1)
 *       DOWN=(+1,0) DL=(+1,-1) LEFT=(0,-1) UL=(-1,-1)
 *     目标格子越界或被 mask 屏蔽 → -1。
 *   扫描序（对“同对角线”用 col 升序做稳定并列）：
 *       DOWN       按 (row 降序, col 升序)
 *       RIGHT      按 (col 升序, row 升序)
 *       DOWN_RIGHT 按 (row+col 降序, col 升序)
 *       DOWN_LEFT  按 (row-col 降序, col 升序)
 *       UP_RIGHT   按 (col-row 降序, col 升序)
 *       UP_LEFT    按 (row+col 升序, col 升序)
 *
 * 1# 胶囊（PIXPILL_SIZE_1_CAPSULE）只需把 mask 的 row0/row1 全置 0，
 *  派生逻辑自动把索引 0-5 视为墙，无需改动其它代码。
 */
#include "pill_geometry.h"

#include <stdlib.h>

/**
 * @defgroup pill_geometry_private_driver pill geometry private driver
 * @brief 文件内私有数据与辅助函数
 * @{
 */

/**
 * @brief  胶囊 LED 掩码（最小事实之一，源自原 liquidsim.h 的 LIQUID_LED_MASK）
 * @note   18 行 × 6 列按行展开，1 = 有效 LED 单元，0 = 墙/空位
 */
static const uint8_t PILL_MASK[PILL_ROWS * PILL_COLS] = {
    0,0,1,1,0,0,   /* row 0 */
    0,1,1,1,1,0,   /* row 1 */
    1,1,1,1,1,1,   /* row 2 */
    1,1,1,1,1,1,   /* row 3 */
    1,1,1,1,1,1,   /* row 4 */
    1,1,1,1,1,1,   /* row 5 */
    1,1,1,1,1,1,   /* row 6 */
    1,1,1,1,1,1,   /* row 7 */
    1,1,1,1,1,1,   /* row 8 */
    1,1,1,1,1,1,   /* row 9 */
    1,1,1,1,1,1,   /* row 10 */
    1,1,1,1,1,1,   /* row 11 */
    1,1,1,1,1,1,   /* row 12 */
    1,1,1,1,1,1,   /* row 13 */
    1,1,1,1,1,1,   /* row 14 */
    1,1,1,1,1,1,   /* row 15 */
    0,1,1,1,1,0,   /* row 16 */
    0,0,1,1,0,0    /* row 17 */
};

/**
 * @brief  LED 索引 → 行下标查找表（最小事实之一，源自原 LIQUID_LED_ROW，96 项）
 */
static const int8_t PILL_ROW[PILL_LED_COUNT] = {
     0, 0,
     1, 1, 1, 1,
     2, 2, 2, 2, 2, 2,
     3, 3, 3, 3, 3, 3,
     4, 4, 4, 4, 4, 4,
     5, 5, 5, 5, 5, 5,
     6, 6, 6, 6, 6, 6,
     7, 7, 7, 7, 7, 7,
     8, 8, 8, 8, 8, 8,
     9, 9, 9, 9, 9, 9,
    10,10,10,10,10,10,
    11,11,11,11,11,11,
    12,12,12,12,12,12,
    13,13,13,13,13,13,
    14,14,14,14,14,14,
    15,15,15,15,15,15,
    16,16,16,16,
    17,17
};

/**
 * @brief  LED 索引 → 列下标查找表（最小事实之一，源自原 LIQUID_LED_COL，96 项）
 */
static const int8_t PILL_COL[PILL_LED_COUNT] = {
      2, 3,
      1, 2, 3, 4,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      0, 1, 2, 3, 4, 5,
      1, 2, 3, 4,
      2, 3
};

/**
 * @brief        胶囊容器边界回调（原 liquidsim.cpp 的 _get_boundary）
 * @param[in]    y 网格行坐标（浮点，允许越出 0..rows-1）
 * @param[out]   *left 输出该高度允许的最小 x
 * @param[out]   *right 输出该高度允许的最大 x
 * @return       无
 * @note         顶部 y <= 1.5 与底部 y > 15.5 为收口段（线性内缩），中段为全宽 [0, 5]
 */
static void pill_get_boundary(float y, float *left, float *right) {
    if (y <= 1.5f) {                          /* 顶部收口 */
        float t = y / 1.5f;
        *left  = 2.0f - t * 2.0f;
        *right = 3.0f + t * 2.0f;
    } else if (y <= 15.5f) {                  /* 中段全宽 */
        *left  = 0.0f;
        *right = 5.0f;
    } else {                                  /* 底部收口 */
        float t = (y - 15.5f) / 1.5f;
        *left  = 0.0f + t * 2.0f;
        *right = 5.0f - t * 2.0f;
    }
}

/**
 * @}
 */

/**
 * @addtogroup pill_geometry_base_driver
 * @{
 */

/**
 * @brief      获取胶囊液体几何描述（mask + 边界回调）
 * @param      无
 * @return     指向几何结构体的指针（静态常量，非 NULL）
 *             - 非 NULL 几何描述地址
 * @note       液体几何为静态常量，勿修改；其内部 mask 与回调长期有效
 */
const liquid_geometry_t *pill_liquid_geometry(void) {
    static const liquid_geometry_t g = {
        PILL_ROWS, PILL_COLS, PILL_MASK, pill_get_boundary
    };
    return &g;  /* 返回静态常量 */
}

/**
 * @brief      获取共享压缩映射表（18×6 格索引 → cells[96] 压缩下标）
 * @param      无
 * @return     指向 rows*cols 项 uint16 映射表（静态，非 NULL）
 *             - 有效格 = 压缩 LED 下标 0..95；墙 = PILL_CELL_INVALID
 * @note 首次调用从 mask 懒构建（此后常驻，无堆分配）
 */
const uint16_t *pill_cell_map(void) {
    static uint16_t s_map[PILL_ROWS * PILL_COLS];
    static uint8_t  s_built;
    if (s_built == 0u) {
        uint16_t n = 0u;
        uint16_t i;
        for (i = 0u; i < (uint16_t)(PILL_ROWS * PILL_COLS); i++) {
            if (PILL_MASK[i] != 0u) {
                s_map[i] = n;             /* 行主序压成 0..95 */
                n++;
            } else {
                s_map[i] = PILL_CELL_INVALID;
            }
        }
        s_built = 1u;
    }
    return s_map;
}

/**
 * @}
 */

/**
 * @addtogroup pill_geometry_private_driver
 * @{
 */

/**
 * @brief  8 邻域行偏移表，顺序与 NEIGHBOR_* 宏一致
 */
static const int8_t DR8[8] = { -1, -1,  0,  1,  1,  1,  0, -1 };

/**
 * @brief  8 邻域列偏移表，顺序与 NEIGHBOR_* 宏一致
 */
static const int8_t DC8[8] = {  0,  1,  1,  1,  0, -1, -1, -1 };

/**
 * @brief        扫描序的“小于”比较函数（严格弱序，供插入排序使用）
 * @param[in]    which 扫描序类型（SCAN_DOWN .. SCAN_UP_LEFT）
 * @param[in]    ra 单元 a 的行下标
 * @param[in]    ca 单元 a 的列下标
 * @param[in]    rb 单元 b 的行下标
 * @param[in]    cb 单元 b 的列下标
 * @return       a 是否应排在 b 之前
 *               - true a 应排在 b 之前
 *               - false a 不应排在 b 之前（含非法 which）
 * @note         主关键字按方向取行/列/对角线和差，次关键字统一用 col 升序做稳定并列
 */
static bool scan_less(int which, int ra, int ca, int rb, int cb) {
    switch (which) {
        case SCAN_DOWN:       /* (row 降序, col 升序) */
            return (ra > rb) || (ra == rb && ca < cb);
        case SCAN_RIGHT:      /* (col 升序, row 升序) */
            return (ca < cb) || (ca == cb && ra < rb);
        case SCAN_DOWN_RIGHT: /* (row+col 降序, col 升序) */
            return (ra + ca > rb + cb) || (ra + ca == rb + cb && ca < cb);
        case SCAN_DOWN_LEFT:  /* (row-col 降序, col 升序) */
            return (ra - ca > rb - cb) || (ra - ca == rb - cb && ca < cb);
        case SCAN_UP_RIGHT:   /* (col-row 降序, col 升序) */
            return (ca - ra > cb - rb) || (ca - ra == cb - rb && ca < cb);
        case SCAN_UP_LEFT:    /* (row+col 升序, col 升序) */
            return (ra + ca < rb + cb) || (ra + ca == rb + cb && ca < cb);
        default:
            return false;
    }
}

/**
 * @brief        按指定方向生成一张扫描顺序表（0..n-1 的一个排列）
 * @param[out]   *out 指向输出缓冲，至少 n 个 uint8_t
 * @param[in]    n 元胞数
 * @param[in]    *row 指向 LED 索引 → 行下标表
 * @param[in]    *col 指向 LED 索引 → 列下标表
 * @param[in]    which 扫描序类型（SCAN_DOWN .. SCAN_UP_LEFT）
 * @return       无
 * @note         采用插入排序，仅在构建拓扑时执行一次（96 项，开销可接受）
 */
static void build_scan(uint8_t *out, int n, const int8_t *row, const int8_t *col,
                       int which) {
    int i, j;
    for (i = 0; i < n; i++) out[i] = (uint8_t)i;             /* 先生成恒等排列 */

    /* 插入排序（一次初始化，96 项，可接受） */
    for (i = 1; i < n; i++) {
        uint8_t key = out[i];
        j = i - 1;
        while (j >= 0 &&
               scan_less(which, row[key], col[key], row[out[j]], col[out[j]])) {
            out[j + 1] = out[j];
            j--;
        }
        out[j + 1] = key;
    }
}

/**
 * @}
 */

/**
 * @addtogroup pill_geometry_base_driver
 * @{
 */

/**
 * @brief        派生并构建落沙元胞拓扑（邻接表 + 6 张扫描序）
 * @param        无
 * @return       拓扑结构体指针
 *               - 非 NULL 构建成功
 *               - NULL 构建失败（内存不足）
 * @note         动态分配，用毕须调用 pill_sand_topology_free 释放
 */
sand_topology_t *pill_sand_topology_build(void) {
    sand_topology_t *topo;
    int8_t *led_lut;      /* (row,col) -> LED 索引，-1 无效 */
    int8_t *neighbors;
    int i, k;

    /* 分配拓扑结构体 */
    topo = (sand_topology_t *)malloc(sizeof(*topo));
    if (!topo) return NULL;                                 /* 内存不足返回空 */

    led_lut = (int8_t *)malloc(sizeof(int8_t) * PILL_ROWS * PILL_COLS);
    neighbors = (int8_t *)malloc(sizeof(int8_t) * PILL_LED_COUNT * 8);
    if (!led_lut || !neighbors) {
        /* 失败回滚 */
        free(led_lut); free(neighbors); free(topo);
        return NULL;
    }

    /* 建 (row,col) -> LED 索引 查表 */
    for (i = 0; i < PILL_ROWS * PILL_COLS; i++) led_lut[i] = -1;
    for (i = 0; i < PILL_LED_COUNT; i++) {
        int r = PILL_ROW[i], c = PILL_COL[i];
        if (PILL_MASK[r * PILL_COLS + c]) {
            led_lut[r * PILL_COLS + c] = (int8_t)i;
        }
    }

    /* 邻接表：8 邻域 */
    for (i = 0; i < PILL_LED_COUNT; i++) {
        int r = PILL_ROW[i], c = PILL_COL[i];
        for (k = 0; k < 8; k++) {
            int nr = r + DR8[k], nc = c + DC8[k];
            int8_t nbr = -1;
            if (nr >= 0 && nr < PILL_ROWS && nc >= 0 && nc < PILL_COLS) {
                nbr = led_lut[nr * PILL_COLS + nc];          /* 越界则保持 -1 */
            }
            neighbors[i * 8 + k] = nbr;
        }
    }

    topo->cell_count = PILL_LED_COUNT;
    topo->neighbors  = neighbors;

    /* 逐张构建 6 个方向的扫描序 */
    for (k = 0; k < SCAN_COUNT; k++) {
        topo->scan[k] = (uint8_t *)malloc(PILL_LED_COUNT);
        if (!topo->scan[k]) {
            /* 失败回滚 */
            int j;
            for (j = 0; j < k; j++) free((void *)topo->scan[j]);
            free(led_lut); free(neighbors); free(topo);
            return NULL;
        }
        build_scan((uint8_t *)topo->scan[k], PILL_LED_COUNT, PILL_ROW, PILL_COL, k);
    }

    free(led_lut);                                          /* 临时查表用毕释放 */
    return topo;                                            /* 成功返回拓扑 */
}

/**
 * @brief      释放 pill_sand_topology_build 构建的拓扑
 * @param[in]  *topo 指向拓扑结构体，允许为 NULL（此时直接返回）
 * @return     无
 * @note       会一并释放 neighbors 与 6 张扫描序数组
 */
void pill_sand_topology_free(sand_topology_t *topo) {
    int k;
    if (!topo) return;                                      /* 空指针直接返回 */
    free((void *)topo->neighbors);
    for (k = 0; k < SCAN_COUNT; k++) free((void *)topo->scan[k]);
    free(topo);
}

/**
 * @}
 */
