# PixPill 流体/粒子模拟算法提取、抽象与移植方案

> 目标：把基于 STM32C011 的 PixPill 固件中的**流体模拟（LiquidSim）**与**沙模拟（SandSim）**算法，
> 从 C++ 类 + STM32 HAL + 特定 LED 驱动的耦合中剥离出来，做成**纯 C、可移植、硬件无关**的算法核心，
> 并给出移植到其它平台（其它 MCU / PC / RTOS）的完整路径。

---

## 1. 现状分析

### 1.1 系统概览

| 项 | 说明 |
|----|------|
| MCU | STM32C011D6Y6（Cortex-M0+ @ 48 MHz，**无 FPU**，32 KB Flash / 6 KB RAM） |
| 传感器 | BMA530 三轴加速度计（I²C，2G 量程，±16384 LSB/g） |
| 显示 | IS31FL3736 12×8 LED 驱动，实际使用 96 个 LED（胶囊形状，18 行 × 6 列） |
| 架构 | 裸机超级循环，无 RTOS；`main.c → cpp_main()` |
| 语言 | 算法/驱动均为 C++（`arm-none-eabi-g++ -Os`），HAL 层为 C |

### 1.2 代码结构

```
Core/                     STM32CubeMX 生成的 HAL（C）
Components/
├── Src/cpp_main.cpp      状态机、手势识别、主循环（~350 行，应用层）
├── Src/liquidsim.cpp     ★ 液体模拟（SPH-like 粒子，本次重点）
├── Src/sandsim.cpp       ★ 沙模拟（落沙元胞自动机）
├── Src/bma530.cpp        BMA530 加速度计驱动（硬件）
├── Src/is31fl3736.cpp    IS31FL3736 LED 驱动（硬件）
├── Src/pixpill_anim.cpp  动画（boot/shutdown/charging/err）
├── Src/inv_sqrt_table.cpp 1/sqrt 查表（512×float = 2KB）
└── Inc/                  头文件 + 静态查表（LED 几何、邻接表、扫描序）
```

### 1.3 流体模拟算法详解（LiquidSim，本次核心）

数据流：

```
加速度计 → 重力向量 → 粒子积分(欧拉+阻尼) → 边界约束(胶囊) → 碰撞/密度压力 → 密度场 → LED PWM
```

各阶段职责与对应函数：

| 原函数 | 职责 | 算法要点 |
|--------|------|----------|
| `_update_gravity()` | 读加速度 → 重力 | `ax/ay = raw/16384`，±0.03g 死区；`gx=-ay*1.4, gy=ax*1.4`（背装+坐标轴旋转） |
| `_update_particles(dt)` | 欧拉积分 | `v += g*dt; v *= 0.88; x += v*dt`，然后边界约束 |
| `_clamp_particle_to_shape()` | 软墙边界 | 距墙 0.3 内施推力 1.4，硬夹取到胶囊边界 |
| `_get_boundary(y)` | 胶囊边界 | 分段线性：顶/底收口（y≤1.5 与 y≥15.5），中部全宽 |
| `_process_collisions()` | 粒子间作用 | ① 线性推开 + 弹性速度交换 ② 表面张力（默认关闭） ③ 密度压力（稠→稀） |
| `_compute_density()` | 双线性密度场 | 每粒子向 4 个最近格点按距离权重分摊 `DENSITY_PER_PARTICLE` |
| `calc()` | 帧入口 | 2 次子步积分 → 密度场 → 夹取到 255 → LED 缓冲 |
| `draw()` | 输出 | 96 个 LED 逐个写 PWM/开关 |

关键参数（集中在 `liquidsim.h` 的宏）：

| 参数 | 值 | 说明 |
|------|-----|------|
| SUBSTEPS | 2 | 子步积分次数（稳定性 vs 速度） |
| LIQUID_DAMPING | 0.88 | 速度阻尼 |
| LIQUID_GRAVITY_SCALE | 1.4 | 重力强度 |
| LIQUID_MIN_DIST | 1.24 | 粒子碰撞最小距离 |
| LIQUID_COLLISION_DAMPING | 0.5 | 碰撞能量损耗 |
| WALL_PUSH_MARGIN/STRENGTH | 0.3 / 1.4 | 软墙参数 |
| DENSITY_PER_PARTICLE | 307 | 每粒子密度贡献 |
| DENSITY_THRESHOLD / PRESSURE | 95 / 3.6 | 密度压力 |
| LIQUID_LED_COUNT | 96 | LED 数 |

### 1.4 沙模拟算法详解（SandSim）

基于经典「落沙」元胞自动机，离散网格（每格一个 `uint8_t`，0=空，1=沙，速度 1~5）：

- 8 方向重力扇区（正交 4 + 对角 4），由加速度分量判定；
- `LED_NEIGHBORS[96][8]` 邻接表 O(1) 查邻居；
- 6 张扫描序表，按重力方向选择，保证同一帧内每个沙粒最多移动一次；
- 正交下落带速度加速（最多连落 5 格），对角方向先主方向、受阻再随机侧滑。

### 1.5 C++ 特性使用清单（需 C 化的点）

| C++ 特性 | 出现位置 | C 替代 |
|----------|----------|--------|
| `class` + 继承 + `virtual`（`SimBase`） | sim_base.h, liquidsim/sandsim | 结构体 + 显式函数（不透明句柄） |
| `enum class` | `SimBase::Status`, `PixPillAnim::Anim` | `typedef enum` |
| 引用参数 `T &` | 构造/成员 | 指针 |
| 构造/析构（`new`/`malloc`/`free`） | 各 sim | `create`/`destroy` 函数对 |
| `static` 成员 | `PixPillAnim::_lut_ready` | 文件级静态或句柄字段 |
| `inline` 成员 | 驱动 getter | 函数或宏 |
| `constexpr` 静态 | 电流限制 | `#define`/`static const` |

### 1.6 与硬件的耦合点（移植必须解耦）

| 耦合 | 具体 | 解耦方式 |
|------|------|----------|
| `#include "main.h"` | STM32 类型/HAL | 换成 `<stdint.h>/<stdbool.h>` |
| BMA530 驱动 | `_update_gravity()` 读传感器 | 重力向量改为**外部注入** |
| IS31FL3736 驱动 | `draw()` 写 LED | 密度/元胞数组**输出给适配层** |
| LED 几何表 | `LIQUID_LED_MASK/ROW/COL` | 抽为 `pill_geometry` 数据模块 |
| 邻接/扫描序表 | `LED_NEIGHBORS`/`SCAN_ORDER_*` | 抽为 `sand_topology` 数据（可派生） |
| `HAL_GetTick` | 动画计时 | 时间由外部传入 |
| `malloc`/`free` | 粒子分配 | 保留但封装，或提供静态内存模式 |

### 1.7 移植过程中发现的隐患

1. **沙模拟对角线分支越界**：原 `sandsim.cpp` 对角线逻辑里 `_sand_now[main_neighbor]` 在
   `main_neighbor == -1`（墙）时会发生**数组越界读写**（沙粒落到角落时可达）。正交分支有 `>= 0`
   检查，对角线分支漏掉了。本移植已在 `sand_sim.c` 补上 `main_neighbor >= 0` 检查并注明。

2. **`int8_t` 越界风险**：`_compute_density` 用 `int8_t` 存 `(int)fx` 等行/列，虽在合法范围内，
   但移植到更大的网格时应改用 `int`（本移植已改为 `int`）。

3. **随机数状态为 `uint16_t`**：LCG `(r*2944925833+12345)&0xDEADBEEF` 依赖 32 位无符号运算再截断到
   16 位，移植时需保留相同语义（本移植已显式化）。

---

## 2. 抽象与模块化设计

### 2.1 分层架构

```
┌─────────────────────────────────────────────────────┐
│  应用层（状态机 / 手势 / 动画 / 电源）               │  ← 原 cpp_main.cpp，目标平台相关
├─────────────────────────────────────────────────────┤
│  硬件适配层（HAL Adapter）                          │  ← 每个目标平台各写一份
│    - 读加速度 → (gx,gy)/(g_row,g_col)               │
│    - 密度场/元胞数组 → 显示                          │
├─────────────────────────────────────────────────────┤
│  ★ 算法核心层（纯 C，硬件无关，本次交付）           │
│    liquid_sim  /  sand_sim  /  inv_sqrt             │
├─────────────────────────────────────────────────────┤
│  几何/拓扑数据层（可替换）                           │
│    pill_geometry（mask/row/col/boundary → 邻接/扫描序）│
└─────────────────────────────────────────────────────┘
```

**核心思想：依赖反转。** 算法核心不再「知道」传感器和显示，只通过：
- **输入**：注入的重力向量（网格坐标系）；
- **输出**：读出的密度场 / 元胞数组；
- **几何**：注入的 mask + 边界回调 / 拓扑数据表。

### 2.2 接口设计（已实现，见 `portable/`）

**液体模拟** `liquid_sim.h`：

```c
liquid_sim_t *liquid_sim_create(const liquid_config_t *cfg);  // 参数 + 几何 + 粒子数
void          liquid_sim_step(liquid_sim_t *sim, float gx, float gy);  // 推一帧
void          liquid_sim_get_density(const liquid_sim_t *sim, float *out); // 读密度
void          liquid_sim_destroy(liquid_sim_t *sim);
```

**沙模拟** `sand_sim.h`：

```c
sand_sim_t *sand_sim_create(const sand_topology_t *topo, uint8_t sand_num);
void        sand_sim_step(sand_sim_t *sim, int16_t g_row, int16_t g_col);
const uint8_t *sand_sim_cells(const sand_sim_t *sim);  // 读元胞占用
void        sand_sim_destroy(sand_sim_t *sim);
```

**几何数据** `pill_geometry.h`：以 `mask + row/col` 为最小事实，**运行时派生**邻接表与 6 张扫描序
（已逐项核对与原手写表一致，见 `pill_geometry.c` 注释）。换显示形状 = 换一套 mask/row/col/boundary。

**可调参数**：原 `#define` 集中到 `liquid_params_t`，`liquid_params_default()` 返回固件默认值。

### 2.3 关键抽象决策

| 决策 | 理由 |
|------|------|
| 重力向量注入而非读传感器 | 加速度计的轴映射/量程/死区是硬件相关，算法只关心「网格坐标下的重力」 |
| 密度场/元胞数组作为输出 | 显示映射（96 LED 的 CS/SW 坐标、1# 胶囊跳过 0-5）是硬件相关 |
| 邻接/扫描序运行时派生 | 它们由 mask+row/col 唯一决定，派生比手抄 6×96+96×8=1344 个数更可靠、更通用 |
| `inv_sqrt` 用 Quake 近似替代 2KB 查表 | 无 FPU 时同样快，无 libm 依赖，无 Flash 占用 |

---

## 3. C 化映射表

| 原 C++ | 新 C |
|--------|------|
| `SimBase::Status` 枚举 | `sim_status_t`（sim_base.h） |
| `class LiquidSim : public SimBase` | `struct liquid_sim`（不透明）+ 前缀函数 |
| `LiquidSim::_particles/_gravity/_random` 成员 | `struct liquid_sim` 内部字段 |
| `LiquidSim::_clamp_particle_to_shape()` | `static void clamp_particle(...)` |
| `LIQUID_LED_MASK` 静态表 | `PILL_MASK[]`（pill_geometry.c） |
| `_get_boundary()` 成员函数 | 函数指针 `geom->get_boundary` |
| `inv_sqrt_table[512]` 查表 | `inv_sqrt()`（Quake 近似） |
| `LED_NEIGHBORS[96][8]` | 运行时派生（`pill_sand_topology_build`） |
| `SCAN_ORDER_GRAVITY_*` | `topo->scan[SCAN_*]`（运行时派生） |

---

## 4. 移植步骤（分阶段）

### 阶段 0：基线确认
- 用桌面 Python 仿真器 `liquid_visual_sim.py` / `sand_visual_sim.py` 作为**行为基准**。
- 记录一组典型输入（倾斜角度序列）与输出（密度/粒子位置）作为回归用例。

### 阶段 1：抽出纯算法（去 `main.h` 依赖）
- 把 `liquidsim.cpp`/`sandsim.cpp` 的 `#include "main.h"` 换成 `<stdint.h>/<stdbool.h>/<string.h>`。
- 删除 BMA530/IS31FL3736 成员，改为「注入重力 + 导出密度/元胞」。

### 阶段 2：C 化（struct + 不透明句柄）
- 按 §3 映射表重写。本次已产出 `portable/` 下的参考实现，可直接使用。

### 阶段 3：几何数据外置
- 用 `pill_geometry`（或目标平台的等效数据）替换硬编码表。
- 移植到其它 LED 排布时，仅需提供新的 `mask/row/col/boundary`。

### 阶段 4：编写目标平台适配层
- 实现「读加速度 → 重力」和「密度/元胞 → 显示」两个薄函数。
- 若目标无 `malloc`，把 `create` 改为「静态缓冲 + 初始化」模式（算法本身不依赖堆逻辑）。

### 阶段 5：接入主循环
- 保留原 `cpp_main.cpp` 的状态机/手势/动画逻辑（或另行 C 化），把其中的 `sim->calc()/draw()`
  替换为 `liquid_sim_step()/get_density()` 与 `sand_sim_step()/cells()`。

### 阶段 6：验证
- PC 上 `example_host.c` 自检（见下）；
- 与 Python 仿真器逐帧对照密度分布；
- 上板后用 `serial-monitor` 观察，核对 RAM/Flash 占用与帧率。

### 编译自检（PC 上）

```bash
cc -std=c99 -Wall -Wextra \
   liquid_sim.c sand_sim.c pill_geometry.c inv_sqrt.c example_host.c \
   -o example_host -lm && ./example_host
```

---

## 5. 风险与注意事项

1. **无 FPU 平台的浮点开销**：M0+ 上 float 全程软浮点。`inv_sqrt` 用整数近似规避了 sqrt；
   其余乘加无法避免，但粒子数（16）很小，与原固件开销一致。
2. **整数提升差异**：原代码多处依赖 `int16_t` 提升为 `int` 的语义，移植时已显式化（见 `sand_sim.c`）。
3. **`bool`/`<stdbool.h>`**：原 C++ 用 `bool`，C 中需 `#include <stdbool.h>`。
4. **内存模型**：参考实现用 `malloc/free`；若目标禁止堆，改为静态缓冲版本（接口不变）。
5. **1# 胶囊变体**：只需把 `PILL_MASK` 的 row0/row1 置 0，派生逻辑自动把 LED 0-5 当墙，
   无需改其它代码（见 `pill_geometry.c` 注释）。

---

## 6. 交付物清单（`porting/`）

```
porting/
├── PixPill算法移植方案.md      本方案
└── portable/
    ├── sim_base.h              通用类型/状态码
    ├── inv_sqrt.h/.c           可移植 1/sqrt（替代 2KB 查表）
    ├── liquid_sim.h/.c         ★ 液体模拟纯 C 核心
    ├── sand_sim.h/.c           ★ 沙模拟纯 C 核心
    ├── pill_geometry.h/.c      胶囊几何/拓扑数据（mask/row/col/boundary → 邻接/扫描序）
    └── example_host.c          PC 自检/演示（无硬件）
```

> 说明：`portable/` 为**参考实现**，与 STM32 固件工程（`Components/`、`Core/`）相互独立，
> 不会参与 EIDE 的固件编译；接入时按 §4 阶段 5 把核心文件加入目标工程并补适配层。
