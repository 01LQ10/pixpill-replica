/**
 * @file      candle_sim.h
 * @brief     可移植模拟蜡烛（Fire2012 火焰热场）核心头文件（18×6 胶囊满屏火焰）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/18  <td>1.0.0    <td>PixPill  <td>first upload（P13：Fire2012 热场 2D 重力化 + 吹熄/复燃轻摇）
 * <tr><td>2026/10/18  <td>1.1.0    <td>PixPill  <td>真机一轮反馈整改：删重力倾斜跟随（方向固定屏底根部，热源只在根行），
 *                                                   降温噪声折半/扩散抖动 25%→3%/烛光抖动降档 —— 火焰稳定优先，仅随加速度阵风波动
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>三轮定稿：方向固定（削减随重力改变方向）保留为唯一削减项，
 *                                                   其余参数恢复 1.0.0 原始值（降温纯随机、抖动基率 25%、烛光抖动 32、阵风增益 255）
 * <tr><td>2026/10/18  <td>1.3.0    <td>PixPill  <td>竖直重力感应：只看 gy 符号（±orient_lsb 死区，配置新增字段），
 *                                                   死区外两态切换屏底/屏顶根部（漂移方向/点火根行随之翻转），
 *                                                   带内保持原向；仍不连续跟随倾斜（gx 不参与换向）
 * </table>
 */

/*
 * candle_sim.h — 可移植模拟蜡烛核心（L1，与 liquid_sim / sand_sim 同级）
 *
 * 算法骨架参考 Mark Kriegsman 的 Fire2012（FastLED 示例，MIT）：
 * 热量场 heat[] 逐 tick 三步推进 —— ① 随机降温 Cooling；② 热量沿“上”
 * 方向从 1/2 步之遥的来向邻居拉取 (d1 + 2×d2)/3（Drift & Diffuse）；
 * ③ 热源根行随机点燃 Sparks（160~255 补热）。本模块的关键取舍
 * （2026-10-18 二轮定稿，真机一轮反馈：火焰不稳、倾斜后从四周乱冒）：
 *   - 竖直两态换向（1.3.0）：只感应竖直分量 gy —— 死区外两态切换
 *     （> +orient_lsb 屏底根部向屏顶舔；< −orient_lsb 屏顶根部向屏底
 *     舔），带内保持原向（横持/斜持不抖动）；**不随倾斜连续跟随**；
 *   - 重力观测只作加速度源：step 内以 |Δg|（扣 0.08g 死区）抬升阵风
 *     gust（tick 内百分比衰减），阵风放大扩散抖动/降温/压暗 → 摇动
 *     产生波动、静置回稳；
 *   - 三轮定稿（2026-10-18）：方向固定为唯一削减项，其余参数恢复
 *     1.0.0 原始值（降温纯随机、扩散抖动基率 25%、全局烛光抖动 32、
 *     阵风增益 255）；
 *   - 输出热量线性量化为 0..63 亮度等级，由 pill_render 按 C8724 gamma 表
 *     转成 PWM；避免软件与硬件重复 gamma，再乘每 tick 全局烛光抖动 flick。
 *
 * 画面（用户定稿）：无烛身，纯火焰占满 18×6 全屏，热源 = 屏底根行
 * （含圆角墙格传导，墙不渲染）。
 * 手势（用户定稿）：轻摇 candle_sim_app = 吹熄 ↔ 复燃（吹熄按 blow_ms
 * 线性淡出到全黑；复燃按 relight_ms 爬升活动量，火花随之起势）。
 *
 * 时间由调用方注入（规则 R3）；仅依赖 <stdint.h>，宿主 cc 可自测
 * （example_host.c candle_test）。输出为 cells[]（有效格 0..63 亮度等级，
 * 行主序过掩码压缩，与 ADR-A2 显示总线同序）。
 */
#ifndef PORTABLE_CANDLE_SIM_H
#define PORTABLE_CANDLE_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup candle_sim_driver candle sim driver
 * @brief candle_sim 模块总组（可移植模拟蜡烛）
 * @{
 */

/**
 * @brief  火焰状态枚举定义
 */
typedef enum {
    CANDLE_STATE_LIT        = 0, /**< 燃烧（活动量爬到 255 后稳燃） */
    CANDLE_STATE_EXTINGUISH = 1, /**< 吹熄中（活动量按 blow_ms 线性衰减，火花已停） */
    CANDLE_STATE_OUT        = 2  /**< 熄灭（全黑待机；再轻摇复燃） */
} candle_state_t;

/**
 * @brief  蜡烛配置结构体定义（创建时一次性传入；0 值字段回落内置默认）
 */
typedef struct {
    const uint8_t *mask;      /**< 指向 rows*cols 掩码（1=有效格），存活期内须有效 */
    uint8_t        rows;      /**< 场地行数（000# 胶囊 = 18） */
    uint8_t        cols;      /**< 场地列数（000# 胶囊 = 6） */
    uint16_t       tick_ms;   /**< 热传播内部节拍 ms（默认 40，25Hz） */
    uint8_t        cooling;   /**< Fire2012 COOLING：每 tick 随机降温 rand(0,cooling+2)，默认 34 */
    uint8_t        sparking;  /**< Fire2012 SPARKING：热源根行点燃概率，实际判据 < sparking/256/tick，默认 96 */
    uint8_t        gust_gain; /**< 阵风增益：扣 0.08g 死区后每 g 的阵风增量 0..255（只影响波动，不影响方向），默认 255 */
    uint8_t        gust_decay;/**< 阵风每 tick 衰减百分比（默认 10，40ms/10% ≈ 1.2s 归零） */
    uint8_t        flicker;   /**< 全局烛光抖动幅度 0..255（每 tick 随机压暗上限），默认 32 */
    uint16_t       blow_ms;   /**< 吹熄淡出时长 ms（默认 400） */
    uint16_t       relight_ms;/**< 复燃起势时长 ms（默认 300） */
    float          orient_lsb;/**< 竖直换向死区 g（默认 0.30）：gy 死区外两态切换屏底/屏顶根部，带内保持原向 */
} candle_config_t;

/**
 * @brief  蜡烛信息快照结构体定义（宿主自检/调试观测用）
 */
typedef struct {
    uint8_t  state;       /**< 当前火焰状态（candle_state_t） */
    uint8_t  level;       /**< 活动量包络 0..255（LIT 爬升 / EXT 衰减） */
    uint8_t  gust;        /**< 当前阵风强度 0..255 */
    uint16_t heat_max;    /**< 有效格最大热量（0..255） */
    uint16_t lit_count;   /**< 有效格亮灯数（cells>0） */
    uint16_t cx_q8;       /**< 热质心列（格坐标 Q8，0..cols×256） */
    uint16_t cy_q8;       /**< 热质心行（格坐标 Q8，0..rows×256） */
    uint32_t ticks;       /**< 累计热传播 tick 数 */
    uint16_t blow_count;  /**< 累计吹熄次数（自检断言用） */
    uint16_t light_count; /**< 累计复燃次数（自检断言用） */
    uint8_t  root_top;    /**< 竖直换向结果（自检断言用）：0 = 屏底根部，1 = 屏顶根部 */
} candle_info_t;

/**
 * @brief  模拟蜡烛对象的不透明句柄前向声明（实际定义在 candle_sim.c）
 */
typedef struct candle_sim candle_sim_t;

/**
 * @defgroup candle_sim_base_driver candle sim base driver
 * @brief candle_sim 公共 API 组
 * @{
 */

/**
 * @brief        创建模拟蜡烛对象（分配热场双缓冲与压缩映射，出生即稳燃）
 * @param[in]    *cfg 指向配置，不允许为 NULL（mask/rows/cols 必填，其余 0 回落默认）
 * @param[in]    seed LCG 种子（首个 step 会混入 now_ms 熵，宿主自测可传固定值）
 * @return       对象句柄
 *             - 非 NULL 创建成功
 *             - NULL 入参非法或内存不足（已释放全部半成品）
 */
candle_sim_t *candle_sim_create(const candle_config_t *cfg, uint32_t seed);

/**
 * @brief        销毁对象并释放全部资源（允许 NULL）
 * @param[in]    *sim 指向对象，允许为 NULL
 * @return       无
 */
void candle_sim_destroy(candle_sim_t *sim);

/**
 * @brief        轻摇应用内操作：吹熄 ↔ 复燃 状态翻转
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无（LIT → 吹熄；EXTINGUISH/OUT → 复燃；计数经 info 观测）
 * @note 由 pill_sim 在蜡烛模式收到轻摇时调用；重摇切模式不经过此函数
 */
void candle_sim_app(candle_sim_t *sim);

/**
 * @brief        推进观测（每渲染帧调用一次）：阵风采样 + 到点执行热传播 tick
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    gx 重力 X 分量（单位 g，死区已在 pill_gravity 应用）——仅用于
 *                  |Δg| 阵风差分（加速度输入 → 火焰波动），不参与换向
 * @param[in]    gy 重力 Y 分量（单位 g，竖直分量）——|Δg| 阵风差分 + 竖直换向：
 *                  死区（±orient_lsb）外两态切换（> +lsb 屏底根部 / < −lsb 屏顶根部），
 *                  带内保持原向（横持/斜持不抖动）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无（渲染结果经 candle_sim_cells 消费）
 * @note 火焰方向为竖直两态（屏底↔屏顶），不随倾斜连续跟随；tick 内部按 tick_ms 自计时
 */
void candle_sim_step(candle_sim_t *sim, float gx, float gy, uint32_t now_ms);

/**
 * @brief        读取当前帧渲染缓冲（行主序过掩码压缩，与 ADR-A2 显示总线同序）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       指向 cell_count 字节亮度缓冲；入参非法返回 NULL
 */
const uint8_t *candle_sim_cells(const candle_sim_t *sim);

/**
 * @brief        读取火焰信息快照（宿主自检/调试用）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[out]   *out 指向输出结构体，不允许为 NULL
 * @return       无
 */
void candle_sim_info(const candle_sim_t *sim, candle_info_t *out);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_CANDLE_SIM_H */
