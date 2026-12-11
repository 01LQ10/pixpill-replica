/**
 * @file      pill_config.h
 * @brief     应用层可调参数集中配置头文件
 * @version   2.12.0
 * @author    PixPill
 * @date      2026-10-08
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>架构骨架：参数集中，ADR-A8
 * <tr><td>2026/10/09  <td>1.1.0    <td>PixPill  <td>修正摇晃/静止阈值为 BMA530 等效原值；新增 PILL_DEBUG_LOG 调试输出主开关
 * <tr><td>2026/10/09  <td>1.2.0    <td>PixPill  <td>移除 Vofa 上位机预览后端宏（Middlewares/Vofa-Lib 整体删除）
 * <tr><td>2026/10/15  <td>1.3.0    <td>PixPill  <td>调试阶段：默认模式改沙；新增 PILL_POWER_EN（nPM1100 未用，电源管理整段剔除）与 PILL_SIM_DEBUG（无屏阶段 ASCII 地图观察通道）
 * <tr><td>2026/10/16  <td>1.4.0    <td>PixPill  <td>新增 PILL_SHIP_FAIL_ERR_MS（船运失败屏幕 ERR 警示时长；低功耗休眠唤醒兜底方案见功能扩展文档）
 * <tr><td>2026/10/16  <td>1.5.0    <td>PixPill  <td>P9 贪吃蛇参数段（节拍/倾角死区/平放暂停/阶段时长，定稿设计见 snake_sim.h 头注释）
 * <tr><td>2026/10/16  <td>1.6.0    <td>PixPill  <td>P10 生命游戏参数段（代间隔/播种密度/停滞判定，定稿设计见 life_sim.h 头注释）
 * <tr><td>2026/10/16  <td>1.7.0    <td>PixPill  <td>手势分工整改：蛇/生命数采样帧 20ms（修摇动检测采样饿死）+ 轻摇半程宏 PILL_SHAKE_FLIPS_APP
 * <tr><td>2026/10/17  <td>1.8.0    <td>PixPill  <td>P11/P12：骰子与俄罗斯方块参数段（翻面/重力曲线/软降/消行，定稿设计见 dice_sim.h / tetris_sim.h 头注释）
 * <tr><td>2026/10/17  <td>1.9.0    <td>PixPill  <td>三轮整改（用户定稿）：方块删自动重力参数（上倾=旋转，下倾=唯一落格动力）；新增看门狗 PILL_WDT_*（防卡死，调试时可关）
 * <tr><td>2026/10/18  <td>2.0.0    <td>PixPill  <td>增加加速度计样本陈旧/恢复阈值与非液体帧间浅睡眠配置
 * <tr><td>2026/10/18  <td>2.1.0    <td>PixPill  <td>看门狗重装值 300→400：ship 阻塞序列 1.1s 需覆盖 LSI 高频端
 *                                                    （60kHz 时 300→1.28s 仅余 0.16s，400→1.71s 余量充足）
 * <tr><td>2026/10/18  <td>2.2.0    <td>PixPill  <td>骰子掷骰过程延长：PILL_DICE_ROLL_MS/FACE_MS 600/80 → 1500/100
 *                                                    （约 7~8 次换面 → 15 次，翻面总时长 0.6s → 1.5s）
 * <tr><td>2026/10/18  <td>2.3.0    <td>PixPill  <td>P13 蜡烛参数段（Fire2012 热场节拍/降温/点燃/倾角/阵风/吹熄复燃）
 * <tr><td>2026/10/18  <td>2.4.0    <td>PixPill  <td>蜡烛真机一轮反馈：删 PILL_CANDLE_LEAN_GAIN（不再随重力倾斜），
 *                                                    FLICKER 32→8、GUST_GAIN 255→96（稳定优先，仅随加速度阵风波动）
 * <tr><td>2026/10/18  <td>2.5.0    <td>PixPill  <td>蜡烛三轮定稿：方向固定（不随重力倾斜）保留为唯一削减项，其余恢复
 *                                                    原始参数：GUST_GAIN 96→255、FLICKER 8→32、降温注释恢复纯随机语义
 * <tr><td>2026/10/18  <td>2.6.0    <td>PixPill  <td>亮度限幅整改：新增 PILL_PWM_MAX（191），gamma 恢复 datasheet 原表后
 *                                                    在 pill_gamma_to_pwm 单点按宏比例缩放（push/fill 全覆盖），全模式
 *                                                    最大亮度一个宏可调，0..63 层次完整保留
 * <tr><td>2026/10/18  <td>2.7.0    <td>PixPill  <td>蜡烛竖直重力感应：新增 PILL_CANDLE_ORIENT_LSB（0.30g）——
 *                                                    竖直换向死区，死区外火焰在屏底/屏顶两态切换，带内保持原向
 * <tr><td>2026/10/19  <td>2.8.0    <td>PixPill  <td>亮度双通道：新增 PILL_ON_PWM（128）——非亮即灭应用（沙/蛇/骰子/
 *                                                    方块/生命/数字/开机·关机·ERR 动画）的亮态 PWM 单独控制，不走
 *                                                    gamma 曲线；PILL_PWM_MAX 限定为分级模式（液体/蜡烛/充电动画呼吸）
 * <tr><td>2026/10/19  <td>2.9.0    <td>PixPill  <td>充电电平滤波：新增 PILL_CHG_FILTER_MS/BITS（100ms×16 位移位寄存器，
 *                                                    全 0/全 1 才确认切换）——快充满 CHG 抖动不再打断充电动画/静止门控
 * <tr><td>2026/10/19  <td>2.10.0   <td>PixPill  <td>方块左右移动再放慢：PILL_TETRIS_MOVE_MS 300→450（操作更从容）
 * <tr><td>2026/10/19  <td>2.11.0   <td>PixPill  <td>静止判定与模式帧率解耦：新增 PILL_STILL_SAMPLE_MS(100ms) 固定
 *                                                    差分采样节拍，PILL_STILL_DELTA_LSB 1250→7800（原版 1250@16ms
 *                                                    等效速度折算 100ms 窗口）—— 修各模式关机时间不一致
 * <tr><td>2026/10/19  <td>2.12.0   <td>PixPill  <td>模式存档：新增 PILL_PERSIST_FLASH_ADDR/MAGIC（flash 末页存关机时
 *                                                    的模式，开机恢复；pill_persist.c 使用）
 * </table>
 */

/*
 * pill_config.h — 全部应用层阈值/周期集中于此（仅宏，无代码）
 *
 * 数值来源见各行括号注释（原版 cpp_main.cpp / Software Design 实测行为）；
 * 标注“待标定”的在 P2/P4 真机联调后修正。修改参数只改本文件。
 * 注意：宏在使用点展开，使用 PILL_DEFAULT_MODE 前需先包含 pill_sim.h。
 */
#ifndef APP_PILL_CONFIG_H
#define APP_PILL_CONFIG_H

/* ===================== 模式 ===================== */
#define PILL_DEFAULT_MODE              PILL_MODE_SAND  /**< 调试阶段先沙（上电直接进沙模拟）；恢复原版默认液体改回 PILL_MODE_LIQUID（摇晃手势切模式不受影响） */

/* ===================== 帧节拍 ===================== */
#define PILL_LIQUID_FRAME_MS           0u    /**< 液体：0 = 不等待尽力而为（原版 liquid runs as fast as possible） */
#define PILL_SAND_DELAY_MIN_MS         20u   /**< 沙自适应延时下限（原版 delay<20 → 20，≈50fps） */
#define PILL_SAND_DELAY_MAX_MS         200u  /**< 沙自适应延时上限（原版 delay>200 → 200，≈5fps） */

/**
 * @brief 沙模式帧延时（原版公式照搬）：100000/(tilt+500)，夹在 [MIN,MAX]
 * @param[in] tilt 倾角量 = |sx|+|sy|（BMA530 2G 等效 LSB）
 * @note 宏多次求值，只允许传入无副作用的简单表达式
 */
#define PILL_SAND_DELAY_MS(tilt)                                             \
    (((((uint32_t)100000u) / (((uint32_t)(tilt)) + 500u)) > PILL_SAND_DELAY_MAX_MS) \
         ? PILL_SAND_DELAY_MAX_MS                                            \
         : (((((uint32_t)100000u) / (((uint32_t)(tilt)) + 500u)) < PILL_SAND_DELAY_MIN_MS) \
                ? PILL_SAND_DELAY_MIN_MS                                     \
                : (((uint32_t)100000u) / (((uint32_t)(tilt)) + 500u))))

/* ===================== 贪吃蛇（P9，2026-10-16 定稿设计） ===================== */
#define PILL_SNAKE_FRAME_MS            20u   /**< 蛇渲染/输入采样帧（ms，50Hz）：摇动检测每主循环只喂一次，帧距须远小于 620ms 窗口；内部 tick 自计时，渲染帧与游戏节拍解耦 */
#define PILL_SNAKE_TICK_MS             400u  /**< 游戏节拍：蛇每 400ms 走一格 */
#define PILL_SNAKE_TICK_MIN_MS         150u  /**< 提速下限（到顶不再加快） */
#define PILL_SNAKE_TICK_STEP_MS        30u   /**< 每档提速量：tick 一次减 30ms */
#define PILL_SNAKE_FOODS_PER_LEVEL     4u    /**< 每 4 个食物提速一档（400→370→…→150） */
#define PILL_SNAKE_TILT_LSB            4096  /**< 操纵死区 ≈14°@16384LSB/g；远低于摇动阈值 10000 → 操纵/切模式手势正交 */
#define PILL_SNAKE_AXIS_RATIO          3u    /**< 换轴迟滞：新主轴须 > 旧主轴 ×3/2（防 45° 斜置抖动换向） */
#define PILL_SNAKE_FLAT_LSB            2400  /**< |sx|+|sy| 低于此 ≈0.15g = 平放暂停（时钟冻结，防“放桌上等死”） */
#define PILL_SNAKE_READY_MS            1000u /**< READY 预热：蛇身闪烁 1s 后自动出发（期间可预操纵） */
#define PILL_SNAKE_DEATH_MS            600u  /**< 死亡动画时长（蛇身 100ms 快闪三亮三灭后熄灭） */
#define PILL_SNAKE_SCORE_MS            2000u /**< 分数展示 2s 后进待机（1Hz 闪烁等摇动重开） */
#define PILL_SNAKE_FOOD_BLINK_MS       250u  /**< 食物闪烁半周期（待机闪烁用 2 倍 = 500ms 半周 = 1Hz） */

/* ===================== 生命游戏（P10，2026-10-16 定稿设计） ===================== */
#define PILL_LIFE_GEN_MS               500u  /**< 代间隔（ms）：半秒一代；进模式自动播新种，灭绝/停滞自动重播 */
#define PILL_LIFE_FRAME_MS             20u   /**< 生命渲染/输入采样帧（ms，50Hz）：代推进由 life_sim 按 now_ms 判定；修“生命模式摇不动”（500ms 帧饿死摇动检测） */
#define PILL_LIFE_SEED_DENSITY         40u   /**< 播种密度 %（96 格约 38 活细胞，小盘面演化最热闹） */
#define PILL_LIFE_STABLE_GENS          10u   /**< 连续 N 代零出生零死亡（卡静物）判停滞并自动重播；种群清零立即重播 */

/* ===================== 骰子（P11，2026-10-17 定稿设计） ===================== */
#define PILL_DICE_FRAME_MS             20u   /**< 骰子渲染/输入采样帧（ms，50Hz）：翻面/定格由 dice_sim 按 now_ms 自计时 */
#define PILL_DICE_ROLL_MS              1500u /**< 掷骰翻面总时长（轻摇触发 → 快速翻面 → 定格；1500/100 = 15 次换面） */
#define PILL_DICE_FACE_MS              100u  /**< 翻面时每面停留（2026-10-18 600/80→1500/100 延长掷骰过程：约 7~8 次换面 → 15 次，100ms=5 帧@20ms 帧周期无节拍损失，且保证与上一面不同） */

/* ===================== 俄罗斯方块（P12，无自动重力；倾角只调软降速度） ===================== */
#define PILL_TETRIS_FRAME_MS           20u   /**< 方块渲染/输入采样帧（ms，50Hz）：软降/旋转/阶段计时由 tetris_sim 按 now_ms 自计时；帧距须远小于 620ms 摇动窗口 */
#define PILL_TETRIS_SOFT_MS            300u  /**< 软降基准间隔（倾角达到死区时；下倾越大按比例加快） */
#define PILL_TETRIS_SOFT_MIN_MS        60u   /**< 软降最小间隔（限制最大速度） */
#define PILL_TETRIS_MOVE_MS            450u  /**< 左右移动重复间隔（固定慢速，不随倾角加快；2026-10-19 300→450 再放慢） */
#define PILL_TETRIS_ROTATE_MS          500u  /**< 上倾旋转最小间隔（固定节拍） */
#define PILL_TETRIS_TILT_LSB           4096  /**< 操纵死区 ≈14°@16384LSB/g；远低于摇动阈值 10000 → 操纵/摇动手势正交 */
#define PILL_TETRIS_AXIS_RATIO         3u    /**< 换轴迟滞：新主轴须 > 旧主轴 ×3/2（防 45° 斜置抖动换向） */
#define PILL_TETRIS_READY_MS           600u  /**< 每个新块准备时长：闪烁 3 次后可软降 */
#define PILL_TETRIS_READY_BLINK_MS     100u  /**< READY 闪烁半周期；100ms × 6 半周期 = 3 次闪烁 / 600ms */
#define PILL_TETRIS_FLASH_MS           200u  /**< 消行闪烁时长（满行 100ms 亮灭两拍）后塌落 */
#define PILL_TETRIS_SCORE_MS           2000u /**< 分数（消行数）常亮 2s 后进待机（闪烁等轻摇重开） */
#define PILL_TETRIS_BLINK_MS           250u  /**< 待机闪烁半周期基数（×2 = 500ms 半周 = 1Hz） */

/* ===================== 蜡烛（P13，Fire2012 热场；2026-10-18 定稿设计） ===================== */
#define PILL_CANDLE_FRAME_MS           20u   /**< 蜡烛渲染/手势采样帧（ms，50Hz）：热传播由 candle_sim 按 tick_ms 自计时 */
#define PILL_CANDLE_TICK_MS            40u   /**< 热传播内部节拍（ms，25Hz）：Fire2012 三步管线逐 tick 推进 */
#define PILL_CANDLE_COOLING            34u   /**< Fire2012 COOLING：每 tick 每格随机降温 rand(0,cooling+2)（标定：过大火焰到不了顶、过小全屏过亮）；待标定 */
#define PILL_CANDLE_SPARKING           96u   /**< Fire2012 SPARKING：每 tick 热源根行点燃概率 ≈N/256（标定：根部亮度/火舌密度）；待标定 */
#define PILL_CANDLE_GUST_GAIN          255u  /**< 阵风增益：|Δg| 扣 0.08g 死区后每 g 抬升的阵风量 0..255（只影响波动，不影响方向；剧烈摇动约 1 帧打满） */
#define PILL_CANDLE_GUST_DECAY         10u   /**< 阵风每 tick 衰减 %（10%/40ms → 约 1.2s 归零，停摇回稳速度） */
#define PILL_CANDLE_FLICKER            32u   /**< 全局烛光抖动幅度 0..255（每 tick 随机压暗上限；阵风另叠加 gust/4） */
#define PILL_CANDLE_BLOW_MS            400u  /**< 吹熄淡出时长（ms，轻摇触发 → 线性变黑） */
#define PILL_CANDLE_RELIGHT_MS         300u  /**< 复燃起势时长（ms，再轻摇 → 活动量爬满、火花随之起势） */
#define PILL_CANDLE_ORIENT_LSB         0.30f /**< 竖直换向死区（g）：|gy| 超过才换向（>0 屏底根部 / <0 屏顶根部），带内保持原向（横持不抖动）；只感应竖直方向，gx 不参与 */

/* ===================== 摇晃手势 ===================== */
#define PILL_SHAKE_THR_LSB             10000 /**< 待标定：原版 SHAKE_THRESHOLD=10000（sx = g×16384 的 BMA530 等效 LSB，ADR-A6 直接复用原值） */
#define PILL_SHAKE_WINDOW_MS           640u  /**< 原版 SHAKE_WINDOW_MS = 620 */
#define PILL_SHAKE_FLIPS               8u    /**< 重摇（模式切换）：8 次方向翻转 = 4 个来回（原版值） */
#define PILL_SHAKE_FLIPS_APP           (PILL_SHAKE_FLIPS / 2u) /**< 轻摇（应用内操作）：触发次数为切换的一半 = 4 次翻转（与重摇共用同一检测器，半程先触发） */

/* ===================== 电源管理 ===================== */
#define PILL_POWER_EN                  1     /**< 1=nPM1100 电源管理全功能（CHG/ERR 事件、静止 22s 关机、SHPACT 船运；硬件已贴片，唤醒=插USB/按SHPHLD键（SW1→U3.11，纯 PMIC 硬件路径，不经 MCU））；0=退化为安全桩（状态恒 OK、静止计时不生效、永不进 SHUTDOWN），npm1100 符号不进镜像 */
#define PILL_STILL_MS                  16000u /**< 原版静止 22s → SHUTDOWN（仅 PILL_POWER_EN=1 时有效；当前 16000 为排障期现场值，量产前恢复 22000） */
#define PILL_SHIP_FAIL_ERR_MS          10000u /**< ship 未生效后的屏幕 ERR 警示时长（ms，仅 PILL_POWER_EN=1）；到时回 RUNNING、下轮静止重试。低功耗休眠唤醒兜底方案见仓库根目录《功能扩展-故障兜底与低功耗唤醒.md》 */
#define PILL_STILL_SAMPLE_MS           100u   /**< 静止差分采样周期（ms）：still_update 每周期才比较一次位移，与模式帧率解耦（修液体/沙全速帧差分过小误判静止、20ms 帧偏敏感的关机时间不一致） */
#define PILL_STILL_DELTA_LSB           7800  /**< 待标定：采样窗口内 |Δsx|+|Δsy| 超过判活动（原版 1250@16ms 帧间差分的等效速度折算 100ms ≈ 7800） */
#define PILL_CHARGE_ANIM_MS            4000u  /**< 充电动画播 4s 后返回模拟 */
#define PILL_CHG_FILTER_MS             100u   /**< 充电电平滤波采样周期（ms）：每周期采一次 CHG 移入移位寄存器 */
#define PILL_CHG_FILTER_BITS           16u    /**< 充电电平滤波移位寄存器位宽：连续 N 次采样全 1 → 确认充电、全 0 → 确认未充电，其余保持（快充满 CHG 抖动去抖，确认时延 = MS×BITS = 1.6s） */
#define PILL_ERR_BLINK_MS              250u   /**< ERR 闪烁 250ms on/off */
#define PILL_GRAVITY_READ_FAIL_LIMIT   3u     /**< 连续 3 次重力读取失败后使样本失效并尝试重初始化 */
#define PILL_GRAVITY_STALE_MS          500u   /**< 最近一次有效样本超过 500ms 未更新即判陈旧 */
#define PILL_GRAVITY_INIT_RETRY_MS     250u   /**< 尚未显示传感器错误时的重初始化间隔 */
#define PILL_GRAVITY_INIT_FAIL_LIMIT   3u     /**< 连续 3 次初始化失败后显示 ER1 */
#define PILL_GRAVITY_ERROR_RETRY_MS    5000u  /**< ER1 显示期间仍每 5s 自动重试初始化 */
#define PILL_GRAVITY_RECOVER_READS     3u     /**< 恢复期间连续 3 次读成功后清除 ER1 */

/* ===================== 模式存档（关机保存 / 开机恢复，2026-10-19 新增） ===================== */
#define PILL_PERSIST_FLASH_ADDR        0x0800FF80u /**< 存档页地址：flash 最后一页（64K 尾部 128B；固件 ~57KB 不占用，链接脚本有越界 ASSERT；标准 flash.ps1 烧 hex 不含此页 → 重烧固件不清存档） */
#define PILL_PERSIST_MAGIC             0x50504D31u /**< 存档魔数 "PPM1"：读到非本值即判无存档/损坏 → 开机保持 PILL_DEFAULT_MODE */

/* ===================== 调试输出 ===================== */
#define PILL_DEBUG_LOG                  1      /**< 主开关：1=保留 App 层 printf 调试输出；0=编译期整体剔除（零代码、参数不求值） */
#define PILL_GRAVITY_DEBUG              0      /**< 分项：1=pill_gravity 每 500ms 打印重力观测（P2 定向核对用；须 PILL_DEBUG_LOG=1） */
#define PILL_SIM_DEBUG                  0      /**< 分项：1=周期打印状态行 + 18×6 ASCII 模拟地图（LED 屏未到货阶段的观察通道；须 PILL_DEBUG_LOG=1，否则与地图代码一并编译剔除） */
#define PILL_SIM_DEBUG_MS               1000u  /**< ASCII 地图打印周期（ms） */

/**
 * @brief 调试打印宏（语句上下文使用）：PILL_DEBUG_LOG=1 时即 printf，=0 时编译期剔除
 * @note 覆盖范围：pill_app 启动/失败日志与模拟 ASCII 地图、pill_power 初始化/船运
 *       日志、pill_gravity 观测；关闭后 App init 失败将无串口输出。使用点须已包含
 *       本头与 <stdio.h>（开关打开时本头会自动带上 <stdio.h>）。BSP/nPM1100 已不反向
 *       依赖本头且自身无日志（原 NPM1100_DEBUG_LOG 初始化 printf 2026-10-16 上移至
 *       pill_power_init，统一走本开关）。
 */
#if PILL_DEBUG_LOG
#include <stdio.h>
#define PILL_LOG(...)                    printf(__VA_ARGS__)
#else
#define PILL_LOG(...)                    do { } while (0)
#endif

/* ===================== 看门狗（2026-10-17 新增：防固件卡死跑飞） ===================== */
#define PILL_WDT_EN                    1     /**< IWDG 独立看门狗主开关：1=pill_app_run 入口即启动、帧循环每帧喂狗（init 失败停机循环不喂 → 约 2.7s 复位重试）；0=整体不编译（断点调试临时关闭：halt 超时会复位） */
#define PILL_WDT_RELOAD                400u  /**< 重装值（0..0xFFF）：超时 = 256×RELOAD/LSI ≈ 2.7s@LSI37.5kHz（批次 30~60kHz → 实际 1.7~3.4s）；须覆盖 ship 阻塞序列 1.1s（npm1100 SHPACT 低100ms+高1000ms，其间不喂狗）——60kHz 端 400→1.71s 仍余 0.6s；正常帧循环最长间隔 ≈200ms，余量充足 */

/* ===================== 动画 ===================== */
#define PILL_BOOT_FRAME_MS             58u    /**< 开机字幕 58ms/帧 × 47 帧 ≈ 2726ms（原版 tick(58)；P14 MANGO 29+18 位置） */

/* ===================== 显示输出后端 ===================== */
#define PILL_RENDER_HW_EN              1    /**< C8724 实屏输出（LED 屏到货且 P3 完成后置 1） */
#define PILL_RENDER_HOST_FRAME_MS      33u  /**< 演示帧间隔 ≈30fps（main.c 扫描演示帧距；原上位机预览通道已随 Vofa-Lib 移除） */
#define PILL_PWM_MAX                   233u /**< 分级模式最大 PWM（0..255）：gamma 表按 (pwm×PILL_PWM_MAX+127)/255 编译期比例缩放，只作用于分级画面（液体/蜡烛/充电动画呼吸），0..63 层次完整保留；二值画面走 PILL_ON_PWM 不经过本宏 */
#define PILL_ON_PWM                    128u /**< 非亮即灭应用的亮态 PWM（0..255）：沙/蛇/骰子/方块/生命/数字/开机·关机·ERR 动画等二值画面专用（非 0 等级一律映射为本值），独立于分级 gamma 曲线，大块满亮不刺眼；舒适度只改本数字 */

#endif /* APP_PILL_CONFIG_H */
