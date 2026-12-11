/**
 * @file      liquid_sim.c
 * @brief     可移植液体（SPH-like）粒子模拟核心实现文件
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
 * 逻辑与原 Components/Src/liquidsim.cpp 逐一对应，仅做以下抽象替换：
 *   class LiquidSim      -> struct liquid_sim（不透明句柄）
 *   _accel/_is31 成员    -> 外部注入重力、外部读取密度
 *   LIQUID_LED_MASK      -> geom->mask（数据注入）
 *   _get_boundary()      -> geom->get_boundary()（回调，缺省矩形）
 *   LIQUID_LED_ROW/COL、_led_lut/_led_buf -> 移除（属显示映射层）
 */
#include "liquid_sim.h"
#include "inv_sqrt.h"

#include <string.h>
#include <stdlib.h>

/**
 * @defgroup liquid_sim_private_driver liquid sim private driver
 * @brief 文件内私有类型、数据与辅助函数
 * @{
 */

/**
 * @brief  单个液体粒子的状态
 */
typedef struct {
    float x, y;      /**< 位置（网格坐标系：x 向右、y 向下，可为亚像素浮点） */
    float vx, vy;    /**< 速度（网格单位 / 时间步） */
} particle_t;

/**
 * @brief  液体模拟对象的实际定义（对外仅为不透明句柄 liquid_sim_t）
 */
struct liquid_sim {
    liquid_params_t   params;      /**< 参数按值拷贝，使外部 config 可安全释放 */
    liquid_geometry_t geom;        /**< 几何按值拷贝（mask 指针仍指向外部，需保持有效） */
    uint8_t           particle_num;/**< 粒子数 */
    particle_t       *particles;   /**< 粒子数组（动态分配） */
    float            *density;     /**< rows*cols 密度场（内部缓冲，动态分配） */
    uint16_t          random;      /**< LCG 随机数状态 */
};

/**
 * @brief  与固件 liquidsim.h 宏一致的默认参数表（只读常量）
 */
static const liquid_params_t kDefaultParams = {
    2,      /**< substeps（原 SUBSTEPS = 2） */
    0.88f,  /**< damping（原 LIQUID_DAMPING = 0.88f） */
    1.4f,   /**< gravity_scale（原 LIQUID_GRAVITY_SCALE = 1.4f） */
    1.0f,   /**< dt（原 LIQUID_DT = 1.0f） */
    1.24f,  /**< min_dist（原 LIQUID_MIN_DIST = 1.24f） */
    0.5f,   /**< collision_damping（原 LIQUID_COLLISION_DAMPING = 0.5f） */
    1,      /**< collision_iters（原 LIQUID_COLLISIONS_ITERS = 1） */
    0.0f,   /**< attract_strength（原 LIQUID_ATTRACT_STRENGTH = 0.0f，关闭） */
    1.80f,  /**< attract_radius（原 LIQUID_ATTRACT_RADIUS = 1.80f） */
    0.3f,   /**< wall_push_margin（原 WALL_PUSH_MARGIN = 0.3f） */
    1.4f,   /**< wall_push_strength（原 WALL_PUSH_STRENGTH = 1.4f） */
    255.0f, /**< density_max_brightness（原 DENSITY_MAX_BRIGHTNESS = 255.0f） */
    307.0f, /**< density_per_particle（原 DENSITY_PER_PARTICLE = 307.0f） */
    95.0f,  /**< density_pressure_threshold（原 LIQUID_DENSITY_PRESSURE_THRESHOLD = 95.0f） */
    3.6f    /**< pressure_strength（原 LIQUID_PRESSURE_STRENGTH = 3.6f） */
};

/**
 * @}
 */

/**
 * @addtogroup liquid_sim_base_driver
 * @{
 */

/**
 * @brief      获取与固件一致的默认参数表
 * @param      无
 * @return     指向默认参数结构体的指针（静态常量，非 NULL）
 *             - 非 NULL 默认参数表地址
 * @note       调用方不得修改该结构体内容
 */
const liquid_params_t *liquid_params_default(void) {
    return &kDefaultParams;                                 /* 返回静态常量表 */
}

/**
 * @}
 */

/**
 * @addtogroup liquid_sim_private_driver
 * @{
 */

/**
 * @brief      线性同余伪随机数推进一次（与固件原实现逐位一致）
 * @param[in]  *state 指向 16 位随机数状态，原地更新
 * @return     新的随机数低 16 位
 * @note       原 LCG：(_random * 2944925833 + 12345) & 0xDEADBEEF，_random 为 uint16_t
 */
static uint16_t lcg_next(uint16_t *state) {
    uint32_t v = ((uint32_t)(*state) * 2944925833u + 12345u) & 0xDEADBEEFu;
    *state = (uint16_t)v;                                   /* 截断为 16 位 */
    return *state;
}

/**
 * @brief        判断网格单元是否为有效 LED 单元
 * @param[in]    *s 指向液体对象
 * @param[in]    row 行下标（可为负）
 * @param[in]    col 列下标（可为负）
 * @return       有效标志
 *               - true 在网格内且 mask 有效
 *               - false 越界或被 mask 屏蔽
 * @note         none
 */
static bool cell_valid(const liquid_sim_t *s, int row, int col) {
    return (row >= 0 && row < (int)s->geom.rows &&
            col >= 0 && col < (int)s->geom.cols &&
            s->geom.mask[row * s->geom.cols + col] != 0);
}

/**
 * @brief        读取指定高度的容器左右边界
 * @param[in]    *s 指向液体对象
 * @param[in]    y 网格行坐标（可为浮点）
 * @param[out]   *left 输出左边界 x
 * @param[out]   *right 输出右边界 x
 * @return       无
 * @note         geom->get_boundary 为 NULL 时退化为矩形 [0, cols-1]
 */
static void boundary_at(const liquid_sim_t *s, float y, float *left, float *right) {
    if (s->geom.get_boundary) {
        s->geom.get_boundary(y, left, right);               /* 回调注入的胶囊形状 */
    } else {
        *left  = 0.0f;
        *right = (float)(s->geom.cols - 1);
    }
}

/**
 * @brief        把粒子约束回胶囊容器内（原 _clamp_particle_to_shape）
 * @param[in]    *s 指向液体对象
 * @param[in]    *p 指向待约束的粒子，位置与速度被原地修正
 * @return       无
 * @note         含底部支撑、顶部反弹、四壁推回与硬夹取四段处理
 */
static void clamp_particle(liquid_sim_t *s, particle_t *p) {
    float left, right;
    float margin   = s->params.wall_push_margin;
    float strength = s->params.wall_push_strength;
    float y_max    = (float)(s->geom.rows - 1);   /* 原硬编码 17.0 */

    boundary_at(s, p->y, &left, &right);          /* 取当前高度的左右边界 */

    /* 底部支撑：仅当粒子落在底部收口内才向上推（原逻辑） */
    if (p->y > y_max - margin) {
        float left_b, right_b;
        boundary_at(s, y_max, &left_b, &right_b);
        if (p->x >= left_b - margin && p->x <= right_b + margin) {
            float depth = p->y - (y_max - margin);
            p->vy -= depth * strength;                           /* 向上推 */
            if (p->vy > 0.0f) p->vy *= 0.2f;                     /* 消能 */
        }
    }
    if (p->y < margin) {                          /* 顶部推回 */
        float depth = margin - p->y;
        p->vy += depth * strength;
        if (p->vy < 0.0f) p->vy *= 0.2f;
    }

    if (p->x < left + margin) {                   /* 左壁推回 */
        p->vx += (left + margin - p->x) * strength;
    }
    if (p->x > right - margin) {                  /* 右壁推回 */
        p->vx -= (p->x - (right - margin)) * strength;
    }

    if (p->x < left)      { p->x = left;  p->vx = 0.0f; }        /* 硬夹取 */
    else if (p->x > right){ p->x = right; p->vx = 0.0f; }

    if (p->y < 0.0f)      p->y = 0.0f;
    if (p->y > y_max)     p->y = y_max;
}

/**
 * @brief        欧拉积分 + 阻尼（原 _update_particles）
 * @param[in]    *s 指向液体对象
 * @param[in]    gx 重力 x 分量
 * @param[in]    gy 重力 y 分量
 * @param[in]    dt 本子步时间步长
 * @return       无
 * @note         每个粒子积分后立即做一次容器约束
 */
static void update_particles(liquid_sim_t *s, float gx, float gy, float dt) {
    uint8_t i;
    float damping = s->params.damping;
    for (i = 0; i < s->particle_num; i++) {
        particle_t *p = &s->particles[i];
        p->vx += gx * dt;                                     /* 重力加速 */
        p->vy += gy * dt;
        p->vx *= damping;                                     /* 速度阻尼 */
        p->vy *= damping;
        p->x  += p->vx * dt;                                  /* 位置积分 */
        p->y  += p->vy * dt;
        clamp_particle(s, p);                                 /* 容器约束 */
    }
}

/**
 * @brief        计算密度场（原 _compute_density，双线性插值）
 * @param[in]    *s 指向液体对象
 * @param[out]   *density 指向 rows*cols 个 float 的接收缓冲
 * @return       无
 * @note         每个粒子向其包围的 4 个网格单元按双线性权重累加密度；
 *               越界或 mask 无效的单元不累加
 */
static void compute_density(liquid_sim_t *s, float *density) {
    uint8_t rows = s->geom.rows, cols = s->geom.cols;
    uint8_t p;
    float per = s->params.density_per_particle;

    memset(density, 0, sizeof(float) * rows * cols);          /* 清零密度场 */

    for (p = 0; p < s->particle_num; p++) {
        float fx = s->particles[p].x;
        float fy = s->particles[p].y;

        int col0 = (int)fx, col1 = col0 + 1;
        int row0 = (int)fy, row1 = row0 + 1;

        float wx1 = fx - (float)col0, wx0 = 1.0f - wx1;       /* 双线性权重 */
        float wy1 = fy - (float)row0, wy0 = 1.0f - wy1;

        float w00 = wx0 * wy0, w10 = wx1 * wy0;
        float w01 = wx0 * wy1, w11 = wx1 * wy1;

        if (cell_valid(s, row0, col0)) density[row0 * cols + col0] += per * w00;
        if (cell_valid(s, row0, col1)) density[row0 * cols + col1] += per * w10;
        if (cell_valid(s, row1, col0)) density[row1 * cols + col0] += per * w01;
        if (cell_valid(s, row1, col1)) density[row1 * cols + col1] += per * w11;
    }
}

/**
 * @brief        粒子间碰撞、表面张力与密度压力处理（原 _process_collisions）
 * @param[in]    *s 指向液体对象
 * @return       无
 * @note         依次执行三段：① 线性推开 + 弹性速度交换；
 *               ② 表面张力（attract_strength > 0 才生效，默认关闭）；
 *               ③ 密度压力（pressure_strength > 0 才生效），最后再做一次容器约束
 */
static void process_collisions(liquid_sim_t *s) {
    float min_dist_sq = s->params.min_dist * s->params.min_dist;
    float attract_sq  = s->params.attract_radius * s->params.attract_radius;
    uint8_t p1, iter;

    /* 1) 线性推开 + 弹性速度交换 */
    for (iter = 0; iter < s->params.collision_iters; iter++) {
        for (p1 = 0; p1 < s->particle_num; p1++) {
            uint8_t p2;
            for (p2 = p1 + 1; p2 < s->particle_num; p2++) {
                particle_t *a = &s->particles[p1];
                particle_t *b = &s->particles[p2];
                float dx = b->x - a->x;
                float dy = b->y - a->y;
                float dist_sq = dx * dx + dy * dy;

                if (dist_sq < 0.001f) {                       /* 重合保护 */
                    a->x -= 0.03f; a->y -= 0.03f;
                    b->x += 0.03f; b->y += 0.03f;
                    continue;
                }

                if (dist_sq < min_dist_sq) {                  /* 发生重叠 */
                    float inv_dist = inv_sqrt(dist_sq);       /* 1/sqrt 近似 */
                    float dist     = 1.0f / inv_dist;
                    float ex = dx * inv_dist;                 /* 单位方向向量 */
                    float ey = dy * inv_dist;
                    float overlap = 0.5f * (s->params.min_dist - dist);

                    a->x -= overlap * ex; a->y -= overlap * ey;   /* 各推开一半 */
                    b->x += overlap * ex; b->y += overlap * ey;

                    float vA = a->vx * ex + a->vy * ey;
                    float vB = b->vx * ex + b->vy * ey;
                    float avg = (vA + vB) * 0.5f * s->params.collision_damping;

                    a->vx += (avg - vA) * ex;                 /* 交换法向速度 */
                    a->vy += (avg - vA) * ey;
                    b->vx += (avg - vB) * ex;
                    b->vy += (avg - vB) * ey;
                }
            }
        }
    }

    /* 2) 表面张力（默认关闭，保留以便调参） */
    if (s->params.attract_strength > 0.0f) {
        for (p1 = 0; p1 < s->particle_num; p1++) {
            uint8_t p2;
            for (p2 = p1 + 1; p2 < s->particle_num; p2++) {
                particle_t *a = &s->particles[p1];
                particle_t *b = &s->particles[p2];
                float dx = b->x - a->x;
                float dy = b->y - a->y;
                float dist_sq = dx * dx + dy * dy;

                if (dist_sq >= min_dist_sq && dist_sq < attract_sq) {
                    float inv_dist = inv_sqrt(dist_sq);
                    float dist     = 1.0f / inv_dist;
                    float ex = dx * inv_dist;
                    float ey = dy * inv_dist;
                    float force = s->params.attract_strength *
                                  (s->params.attract_radius - dist);
                    a->vx += force * ex; a->vy += force * ey;   /* 相互吸引 */
                    b->vx -= force * ex; b->vy -= force * ey;
                }
            }
        }
    }

    /* 3) 密度压力：由稠密区推向稀疏区 */
    if (s->params.pressure_strength > 0.0f) {
        uint8_t cols = s->geom.cols;
        uint8_t i;

        compute_density(s, s->density);                        /* 重算密度场 */

        for (i = 0; i < s->particle_num; i++) {
            particle_t *p = &s->particles[i];
            int row = (int)(p->y + 0.5f);
            int col = (int)(p->x + 0.5f);

            if (!cell_valid(s, row, col)) continue;            /* 无效单元跳过 */

            float d = s->density[row * cols + col];
            if (d <= s->params.density_pressure_threshold) continue;   /* 未超阈值 */

            float excess = (d - s->params.density_pressure_threshold) /
                           s->params.density_max_brightness;
            float push_x = 0.0f, push_y = 0.0f, total_w = 0.0f;
            int dr, dc;

            /* 统计 8 邻域中更稀疏单元的加权梯度方向 */
            for (dr = -1; dr <= 1; dr++) {
                for (dc = -1; dc <= 1; dc++) {
                    int nr, nc;
                    float diff, w;
                    if (dr == 0 && dc == 0) continue;          /* 跳过自身 */
                    nr = row + dr; nc = col + dc;
                    if (!cell_valid(s, nr, nc)) continue;
                    diff = d - s->density[nr * cols + nc];
                    if (diff > 0.0f) {
                        w = diff / s->params.density_max_brightness;
                        push_x += (float)dc * w;
                        push_y += (float)dr * w;
                        total_w += w;
                    }
                }
            }

            if (total_w > 0.001f) {                            /* 存在压差 */
                push_x /= total_w;                             /* 归一化梯度 */
                push_y /= total_w;
                p->vx += push_x * excess * s->params.pressure_strength;
                p->vy += push_y * excess * s->params.pressure_strength;
            }
        }
    }

    /* 收尾：再夹一次 + 越界安全复位到中心 */
    {
        float cx = (float)(s->geom.cols - 1) * 0.5f;
        float cy = (float)(s->geom.rows - 1) * 0.5f;
        uint8_t i;
        for (i = 0; i < s->particle_num; i++) {
            particle_t *p = &s->particles[i];
            clamp_particle(s, p);
            if (p->y < 0.0f || p->y > (float)s->geom.rows ||
                p->x < -1.0f || p->x > (float)(s->geom.cols + 1)) {
                p->x = cx; p->y = cy; p->vx = 0.0f; p->vy = 0.0f;   /* 复位到中心 */
            }
        }
    }
}

/**
 * @}
 */

/**
 * @addtogroup liquid_sim_base_driver
 * @{
 */

/**
 * @brief        创建液体模拟对象
 * @param[in]    *cfg 指向液体配置结构体（内部按值拷贝，但 params/geom 指向的数据须保持有效）
 * @return       液体对象指针
 *               - 非 NULL 创建成功
 *               - NULL 创建失败（入参非法或内存不足）
 * @note         对象使用完毕须调用 liquid_sim_destroy 释放
 */
liquid_sim_t *liquid_sim_create(const liquid_config_t *cfg) {
    liquid_sim_t *s;
    uint8_t i;
    uint8_t rows, cols;

    /* 检查入参 */
    if (!cfg || !cfg->params || !cfg->geom || !cfg->geom->mask) return NULL;

    /* 分配句柄 */
    s = (liquid_sim_t *)malloc(sizeof(*s));
    if (!s) return NULL;                                      /* 内存不足返回空 */

    s->params = *cfg->params;                                 /* 参数按值拷贝 */
    s->geom   = *cfg->geom;                                   /* 几何按值拷贝 */
    s->particle_num = cfg->particle_num;
    s->random = 131;   /* 原构造器初值 */

    rows = s->geom.rows; cols = s->geom.cols;

    /* 分配粒子数组与密度缓冲 */
    s->particles = (particle_t *)malloc((size_t)s->particle_num * sizeof(particle_t));
    s->density   = (float *)malloc(sizeof(float) * rows * cols);

    if (!s->particles || !s->density) {
        /* 失败回滚 */
        free(s->particles); free(s->density); free(s);
        return NULL;
    }

    /* 初始化粒子：在掩码有效单元内随机放置（原 init()） */
    for (i = 0; i < s->particle_num; i++) {
        particle_t *p = &s->particles[i];
        bool valid = false;
        p->vx = 0.0f; p->vy = 0.0f;                            /* 初速为 0 */

        while (!valid) {
            uint8_t row = s->random % rows;
            uint8_t col = s->random % cols;
            lcg_next(&s->random);
            if (!s->geom.mask[row * cols + col]) continue;     /* 跳过无效单元 */
            p->x = (float)col + 0.5f;                          /* 落在单元中心 */
            p->y = (float)row + 0.5f;
            valid = true;
        }
    }

    return s;                                                  /* 成功返回句柄 */
}

/**
 * @brief      销毁液体模拟对象并释放其占用的内存
 * @param[in]  *sim 指向液体对象，允许为 NULL（此时直接返回）
 * @return     无
 * @note       不会释放 params/geom 中的数据，它们由调用方自行管理
 */
void liquid_sim_destroy(liquid_sim_t *sim) {
    if (!sim) return;                                          /* 空指针直接返回 */
    free(sim->particles);
    free(sim->density);
    free(sim);
}

/**
 * @brief        推进一帧液体模拟
 * @param[in]    *sim 指向液体对象
 * @param[in]    gx 已映射到网格坐标系的重力 x 分量（含 gravity_scale，向右为正）
 * @param[in]    gy 已映射到网格坐标系的重力 y 分量（含 gravity_scale，向下为正）
 * @return       无
 * @note         每帧按 substeps 分子步执行“积分 + 碰撞”，最后重算一次密度场
 */
void liquid_sim_step(liquid_sim_t *sim, float gx, float gy) {
    float dt_sub;
    uint8_t ss;
    if (!sim) return;                                          /* 空指针直接返回 */

    dt_sub = sim->params.dt / (float)sim->params.substeps;     /* 子步长 */
    for (ss = 0; ss < sim->params.substeps; ss++) {
        update_particles(sim, gx, gy, dt_sub);                 /* 积分 + 约束 */
        process_collisions(sim);                               /* 碰撞 + 压力 */
    }

    /* 最终密度场（原 calc() 结尾用于 LED 缓冲区） */
    compute_density(sim, sim->density);
}

/**
 * @brief        读取当前密度场
 * @param[in]    *sim 指向液体对象
 * @param[out]   *out 指向接收缓冲，至少 rows*cols 个 float
 * @return       无
 * @note         数值范围约 [0, 255]，夹取与映射到 LED 亮度由适配层负责
 */
void liquid_sim_get_density(const liquid_sim_t *sim, float *out) {
    size_t n;
    if (!sim || !out) return;                                  /* 入参非法直接返回 */
    n = (size_t)sim->geom.rows * sim->geom.cols;
    memcpy(out, sim->density, n * sizeof(float));              /* 拷贝密度场 */
}

/**
 * @brief        读取粒子数
 * @param[in]    *sim 指向液体对象
 * @return       粒子数
 *               - 0 当入参为 NULL 时
 *               - 其它值 粒子总数
 * @note         none
 */
uint8_t liquid_sim_particle_count(const liquid_sim_t *sim) {
    return sim ? sim->particle_num : 0;
}

/**
 * @}
 */
