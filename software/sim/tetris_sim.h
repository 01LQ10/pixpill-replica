/**
 * @file      tetris_sim.h
 * @brief     可移植俄罗斯方块游戏核心头文件（6×14 场地，倾角操纵）
 * @version   1.4.0
 * @author    PixPill
 * @date      2026-10-18
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/17  <td>1.0.0    <td>PixPill  <td>first upload（P12：与沙/液/蛇/骰子/生命同级的方块模式）
 * <tr><td>2026/10/17  <td>1.1.0    <td>PixPill  <td>二轮整改（用户定稿）：删自动重力（平放静止降难度），上倾 = 旋转 90°；
 *                                                   修消行后卡死（FLASH 塌落出块后回 RUNNING）；渲染改走 cell_map 压缩（修屏上错位）
 * <tr><td>2026/10/18  <td>1.2.0    <td>PixPill  <td>放慢操纵；新块 READY 闪烁；消行后令无支撑组件下落
 * <tr><td>2026/10/19  <td>1.3.0    <td>PixPill  <td>修级联消行延迟识别：组件下落补满的新行立即再进 FLASH 级联闪烁
 * <tr><td>2026/10/19  <td>1.4.0    <td>PixPill  <td>取消悬空掉落，恢复原版消行逻辑（删行即上方整体下移，
 *                                                   悬空块保持悬空；settle 与级联重扫入恢复区）
 * </table>
 */

/*
 * tetris_sim.h — L1 可移植俄罗斯方块核心（L1，与 snake_sim 同级）
 *
 * 硬件约束决定的设计（2026-10-18 更新）：
 *   - 场地：行 2..15 的完整 6×14 矩形（000# 胶囊上下圆角行留空作边距）；
 *     四周为硬墙（不环绕），蛇的全环绕不适用于方块；
 *     渲染经 cell_map 压缩（cells[] 为过掩码压缩序，2026-10-17 修屏上错位）。
 *   - 输入（无按键，唯一输入 = SC7A20H 重力；二轮定稿：无自动重力，降难度）：
 *       左/右倾（主轴 ≥ tilt_lsb，换轴 3/2 迟滞）= 固定节拍移动（方向保持每 move_ms 重复）；
 *       下倾保持 = 软降（倾角幅度越大越快，触底即锁定）——下落唯一动力；
 *       上倾沿 = 顺时针旋转 90°（受阻不转，无踢墙；rotate_ms 冷却防快速反复旋转）；
 *       平放 = 静止不动（方块不会自动下落，无时间压力）；
 *       轻摇 = 无应用内操作（旋转已改走上倾；开局/重开仍走轻摇 start）。
 *   - 消行：整行满 → 闪烁 flash_ms 后整行塌落、无支撑连通块下落、闪烁准备后出块；
 *     堆顶（出生被挡）→ 分数显示 score_ms → IDLE 闪烁等轻摇重开。
 *   - 生命周期：STANDBY（进模式：空场地 + 静止预览块，无限等待）→ 轻摇 start →
 *     READY（新块闪烁 3 次 / 600ms，可横移和旋转，不可软降）→ RUNNING →
 *     [FLASH 消行闪烁] → … → SCORE → IDLE。
 *   - 与摇动手势正交：操纵阈值 tilt_lsb(4096) 远低于摇动阈值 10000；620ms 窗口内
 *     4 次 sx 翻转（轻摇）须 ~3.2Hz 硬甩，正常倒腾方块达不到。
 * 依赖边界：仅 <stdint.h>，时间由调用方注入（规则 R3，宿主可测）。
 */
#ifndef SIM_TETRIS_SIM_H
#define SIM_TETRIS_SIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TETRIS_FIELD_TOP 2u  /**< 场地顶（屏行；圆角行 0..1 留空作边距） */
#define TETRIS_FIELD_H   14u /**< 场地高（行 2..15） */
#define TETRIS_FIELD_W   6u  /**< 场地宽（满 6 列） */

#define TETRIS_STATE_STANDBY 0u /**< 待机屏（进模式落此；轻摇 start 开局） */
#define TETRIS_STATE_READY   1u /**< 新块准备：活动块闪烁，可横移和旋转，不可软降 */
#define TETRIS_STATE_RUNNING 2u /**< 进行中：下倾软降 + 操纵，无自动重力 */
#define TETRIS_STATE_FLASH   3u /**< 消行闪烁（满行快闪，随后塌落） */
#define TETRIS_STATE_SCORE   4u /**< 分数显示（常亮 score_ms） */
#define TETRIS_STATE_IDLE    5u /**< 待机：分数闪烁，等待轻摇重开 */

typedef struct tetris_sim tetris_sim_t; /**< 方块对象（.c 内完整定义） */

/**
 * @brief  方块参数表（0 字段 = 用内置默认；固件侧数值在 pill_config.h）
 */
typedef struct
{
    uint32_t soft_ms;      /**< 软降基准间隔（下倾达到死区幅度时） */
    uint32_t soft_min_ms;  /**< 软降最小间隔（限制最大速度） */
    uint32_t move_ms;      /**< 左右移动重复间隔 */
    uint32_t rotate_ms;    /**< 上倾旋转最小间隔 */
    int16_t  tilt_lsb;     /**< 操纵死区（LSB） */
    uint8_t  axis_ratio;   /**< 换轴迟滞：新主轴 > 旧主轴 × ratio/2 */
    uint32_t ready_ms;     /**< 新块准备闪烁时长 */
    uint32_t ready_blink_ms; /**< READY 闪烁半周期 */
    uint32_t flash_ms;     /**< 消行闪烁时长 */
    uint32_t score_ms;     /**< 分数常亮时长 */
    uint32_t blink_ms;     /**< IDLE 闪烁半周期基数 */
    const uint16_t *cell_map; /**< 格索引 → cells 下标压缩映射（pill_cell_map()；
                               * NULL = 行主序直写，仅宿主调试用） */
} tetris_config_t;

/**
 * @brief  方块运行时信息（宿主自检断言用）
 */
typedef struct
{
    uint8_t state;  /**< TETRIS_STATE_* */
    uint8_t lines;  /**< 消行数（99 封顶） */
    uint8_t level;  /**< 关卡 = lines / 10（仅信息展示；无自动重力，不再影响节拍） */
    int8_t  px;     /**< 活动块列（场地坐标 0..5，左上为基准位） */
    int8_t  py;     /**< 活动块行（场地坐标 0..13） */
    uint8_t prot;   /**< 活动块旋转态 0..3 */
    uint8_t pkind;  /**< 活动块种类 0..6（I,O,T,S,Z,J,L） */
} tetris_info_t;

/**
 * @brief        创建方块对象
 * @param[in]    *cfg 参数表（NULL 或 0 字段 = 内置默认）
 * @param[in]    seed 随机种子（首个 step 混入 now_ms 熵后才可预测）
 * @return       对象指针；内存不足返回 NULL（调用方负责 destroy）
 */
tetris_sim_t *tetris_sim_create(const tetris_config_t *cfg, uint32_t seed);

/**
 * @brief        销毁方块对象（NULL 安全）
 * @param[in]    *sim 指向对象
 * @return       无
 */
void tetris_sim_destroy(tetris_sim_t *sim);

/**
 * @brief        重置一局（场地清空、分数清零，落 STANDBY 待机屏）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 在“进方块模式”时调用；时间基线取最近一次 step 的 now
 */
void tetris_sim_restart(tetris_sim_t *sim);

/**
 * @brief        开局（restart + 出生方块 + 直达 READY；轻摇在 STANDBY/SCORE/IDLE 走此入口）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 由 pill_sim 的 pill_sim_app_action 在轻摇达标时调用；
 * READY/RUNNING/FLASH 中不响应轻摇（防误触丢局）
 */
void tetris_sim_start(tetris_sim_t *sim);

/**
 * @brief        顺时针旋转活动块 90°（受阻不转，无踢墙）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @return       无
 * @note 仅 READY/RUNNING 响应；上倾操纵沿由 step 内部分发到此（保持不连转），
 *       亦可由宿主测试直接调用
 */
void tetris_sim_rotate(tetris_sim_t *sim);

/**
 * @brief        推进状态机（重力/操纵/消行/阶段计时/渲染）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    sx X 轴等效 LSB（右正）
 * @param[in]    sy Y 轴等效 LSB（下正）
 * @param[in]    now_ms 当前毫秒时刻（时间注入）
 * @return       无
 */
void tetris_sim_step(tetris_sim_t *sim, int16_t sx, int16_t sy, uint32_t now_ms);

/**
 * @brief        读取显示缓冲（96 字节行主序：锁定/分数 63，活动块 48）
 * @param[in]    *sim 指向对象
 * @return       缓冲指针；NULL 入参为 NULL
 */
const uint8_t *tetris_sim_cells(const tetris_sim_t *sim);

/**
 * @brief        读取运行时信息
 * @param[in]    *sim 指向对象
 * @param[out]   *out 输出信息
 * @return       无
 */
void tetris_sim_info(const tetris_sim_t *sim, tetris_info_t *out);

/**
 * @brief        [宿主自检专用] 按位掩码预填充场地某行（bit0=col0）
 * @param[in]    *sim 指向对象，不允许为 NULL
 * @param[in]    y 场地行 0..13
 * @param[in]    cols_mask 列掩码（0x3F = 整行满）
 * @return       无
 * @note 生产代码勿调用——仅供 test 脚本搭消行/堆顶场景（约 20 字节开销）
 */
void tetris_sim_debug_fill(tetris_sim_t *sim, uint8_t y, uint8_t cols_mask);

#ifdef __cplusplus
}
#endif

#endif /* SIM_TETRIS_SIM_H */
