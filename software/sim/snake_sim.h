/**
 * @file      snake_sim.h
 * @brief     可移植贪吃蛇游戏核心头文件（倾角导航，18×6 胶囊场地）
 * @version   1.3.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/16  <td>1.0.0    <td>PixPill  <td>first upload（P9：与沙/液同级的第三种模拟模式）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>手势分工整改：新增 STANDBY 待机屏（进模式不自动开局）+ snake_sim_start（轻摇开局/重开）
 * <tr><td>2026/10/17  <td>1.2.0    <td>PixPill  <td>P13 整改：分数改躺平横屏显示（pill_digits 共享渲染，两数间隔 2 行）
 * <tr><td>2026/10/18  <td>1.3.0    <td>PixPill  <td>方向控制整改（真机二轮反馈：前后来回倾斜咬尾死亡）：禁反向改对照
 *                                                   上次实际移动方向 move_dir，tick 内换轴连摆两转也无法把方向摆成 180°
 * </table>
 */

/*
 * snake_sim.h — 可移植贪吃蛇游戏核心（L1，与 liquid_sim / sand_sim 同级）
 *
 * 硬件约束决定的设计（2026-10-16 定稿，与用户确认）：
 *   - 输入唯一 = SC7A20H 重力（无按键），采用倾角绝对导航：
 *       sx>0→右 sx<0→左 sy>0→下 sy<0→上（网格坐标系：x 右为正、y 下为正）；
 *       主轴分量 ≥ tilt_lsb（默认 4096 ≈ 14°）才视为有效操纵；
 *       换轴需新主轴 > 旧主轴 × axis_ratio/2（默认 3/2 迟滞，防 45° 斜置抖动）；
 *       禁止 180° 反向（对照上次实际移动方向判定，防 tick 内换轴连摆两转
 *       把方向摆反咬尾；掉头须先转过垂直方向 = 隔一步再反向）；
 *       |sx|+|sy| < flat_lsb（默认 2400 ≈ 0.15g）= 平放暂停（时钟冻结，防"放桌上等死"）。
 *   - 与摇动手势数学正交（2026-10-16 手势分工整改）：模式切换 = 重摇（620ms 内 8 次翻转），
 *     应用内操作 = 轻摇（同一检测器半程 4 次翻转）；操纵的 sx 符号翻转须绕垂直轴走两个
 *     tick（≥800ms），620ms 窗口内操纵最多产生 1 次翻转 → 两级阈值都摸不到。
 *   - 场地 = mask 有效格（000# 胶囊 18 行 × 6 列，圆角 12 格为墙）；
 *     四向全环绕：蛇走到该行/列有效格尽头 → 绕到同一线另一端（create 时预计算范围表）。
 *   - 生命周期：STANDBY（待机屏：静态起始蛇形无限等待，进模式/restart 落此）→
 *     轻摇经 pill_sim 分发 snake_sim_start → READY（1s 闪烁预热，可预操纵）→
 *     RUNNING（tick 步进）→ 死亡动画 → 分数显示 2s → IDLE（分数 1Hz 闪烁等待；
 *     轻摇重开 = start 直达 READY，重摇切模式由 pill_sim 层分流，本核心只提供 restart/start）。
 *   - 无硬件随机数：16 位 LCG；首次 step 以 now_ms 混入熵（每次上电食物序列不同）。
 *
 * 时间由调用方注入（规则 R3）；仅依赖 <stdint.h>，宿主 cc 可自测（example_host.c）。
 * 输出为 cells[]（有效格 0..63 亮度等级，行主序过掩码压缩，与 ADR-A2 显示总线同序）。
 */
#ifndef PORTABLE_SNAKE_SIM_H
#define PORTABLE_SNAKE_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup snake_sim_driver snake sim driver
 * @brief snake_sim 模块总组（可移植贪吃蛇游戏）
 * @{
 */

/**
 * @brief  游戏状态枚举定义（info 接口与 pill_sim 分流判断用）
 */
#define SNAKE_STATE_STANDBY 0u /**< 待机屏：静态起始蛇形无限等待（进模式/restart 落此；轻摇 start 开局） */
#define SNAKE_STATE_READY   1u /**< 预热：蛇身闪烁，可预操纵，倒计时完自动出发 */
#define SNAKE_STATE_RUNNING 2u /**< 进行中：tick 步进 */
#define SNAKE_STATE_DEAD    3u /**< 死亡动画：蛇身快闪后熄灭 */
#define SNAKE_STATE_SCORE   4u /**< 分数显示（常亮 2s） */
#define SNAKE_STATE_IDLE    5u /**< 待机：分数 1Hz 闪烁，等待外部重开 */

/**
 * @brief  游戏配置结构体定义（创建时一次性传入；0 值字段回落内置默认）
 */
typedef struct {
    const uint8_t *mask;            /**< 指向 rows*cols 掩码（1=有效格），存活期内须有效 */
    uint8_t        rows;            /**< 场地行数（000# 胶囊 = 18） */
    uint8_t        cols;            /**< 场地列数（000# 胶囊 = 6） */
    uint16_t       tick_ms;         /**< 游戏节拍 ms（默认 400） */
    uint16_t       tick_min_ms;     /**< 提速下限 ms（默认 150） */
    uint16_t       tick_step_ms;    /**< 每 foods_per_level 个食物提速 ms（默认 30） */
    uint8_t        foods_per_level; /**< 每 N 个食物提速一次（默认 4） */
    uint16_t       tilt_lsb;        /**< 操纵死区 LSB（默认 4096 ≈ 14°，远低于摇动阈值 10000） */
    uint8_t        axis_ratio;      /**< 换轴迟滞 ×ratio/2（默认 3 = 新轴须 > 旧轴×1.5） */
    uint16_t       flat_lsb;        /**< 平放暂停阈值 |sx|+|sy|（默认 2400 ≈ 0.15g） */
    uint32_t       ready_ms;        /**< READY 预热时长 ms（默认 1000） */
    uint32_t       death_ms;        /**< 死亡动画时长 ms（默认 600） */
    uint32_t       score_ms;        /**< 分数显示时长 ms（默认 2000，到时进 IDLE） */
    uint16_t       food_blink_ms;   /**< 食物/IDLE 闪烁半周期 ms（默认 250；IDLE 用 4 倍） */
} snake_config_t;

/**
 * @brief  游戏信息快照结构体定义（宿主自检/调试观测用）
 */
typedef struct {
    uint8_t state;   /**< 当前状态（SNAKE_STATE_*） */
    uint8_t head_r;  /**< 蛇头行坐标 */
    uint8_t head_c;  /**< 蛇头列坐标 */
    uint8_t length;  /**< 当前长度（恒 = 3 + score） */
    uint8_t score;   /**< 当前分数（显示上限 99） */
    uint8_t dir;     /**< 当前方向（0=上 1=下 2=左 3=右，同 snake_sim.c 内部编码） */
    uint8_t food_r;  /**< 食物行坐标（自检脚本据此规划吃食路径） */
    uint8_t food_c;  /**< 食物列坐标 */
} snake_info_t;

/**
 * @brief  贪吃蛇对象的不透明句柄前向声明（实际定义在 snake_sim.c）
 */
typedef struct snake_sim snake_sim_t;

/**
 * @defgroup snake_sim_base_driver snake sim base driver
 * @brief snake_sim 公共 API 组
 * @{
 */

/**
 * @brief        创建贪吃蛇对象（建环绕范围表/有效格表/格映射，随即进入 STANDBY 待机屏）
 * @param[in]    *cfg 指向游戏配置，不允许为 NULL（mask/rows/cols 必填，其余 0 回落默认）
 * @param[in]    seed LCG 种子（首个 step 会混入 now_ms 熵，宿主自测可传固定值）
 * @return       对象句柄
 *             - 非 NULL 创建成功
 *             - NULL 入参非法或内存不足（已释放全部半成品）
 */
snake_sim_t *snake_sim_create(const snake_config_t *cfg, uint32_t seed);

/**
 * @brief        销毁对象并释放全部资源（允许 NULL）
 * @param[in]    *sim 指向对象，允许为 NULL
 * @return       无
 */
void snake_sim_destroy(snake_sim_t *sim);

/**
 * @brief        重新开局（蛇长 3 居中、分数清零、回 STANDBY 待机屏；时间基线取最近一次 step 的 now）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 在"进蛇模式"时调用（进模式必开新局，但停在待机屏不自动开局）
 */
void snake_sim_restart(snake_sim_t *sim);

/**
 * @brief        开局（restart + 直达 READY 预热；轻摇在 STANDBY/DEAD/SCORE/IDLE 统一走此入口）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 的 pill_sim_app_action 在轻摇达标时调用；READY/RUNNING 中不响应轻摇
 */
void snake_sim_start(snake_sim_t *sim);

/**
 * @brief        推进游戏（内部含 STANDBY/READY/RUNNING/DEAD/SCORE/IDLE 全状态机与渲染）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    sx X 轴重力 LSB（gx×16384，右为正）
 * @param[in]    sy Y 轴重力 LSB（gy×16384，下为正）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无（渲染结果经 snake_sim_cells 消费）
 * @note 平放（|sx|+|sy| < flat_lsb）时 READY 倒计时与 RUNNING 时钟一并冻结
 */
void snake_sim_step(snake_sim_t *sim, int16_t sx, int16_t sy, uint32_t now_ms);

/**
 * @brief        读取当前帧渲染缓冲（行主序过掩码压缩，与 ADR-A2 显示总线同序）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       指向 cell_count 字节亮度缓冲（有效期待到下一次 step）；入参非法返回 NULL
 */
const uint8_t *snake_sim_cells(const snake_sim_t *sim);

/**
 * @brief        读取游戏信息快照（宿主自检/调试用）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[out]   *out 指向输出结构体，不允许为 NULL
 * @return       无
 */
void snake_sim_info(const snake_sim_t *sim, snake_info_t *out);

/**
 * @}
 */

/**
 * @}
 */

#ifdef __cplusplus
}
#endif

#endif /* PORTABLE_SNAKE_SIM_H */
