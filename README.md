# PixPill-Lite

> 96 颗 LED 药丸互动吊坠的低成本复刻：重力流体模拟 + 七种玩法，PY32F030 + nPM1100，纯 C 裸机固件。

[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![Build: CMake+Ninja](https://img.shields.io/badge/build-CMake%2BNinja-blue)
![Host-test: sim self-check](https://img.shields.io/badge/host--test-passing-brightgreen)
![Flash: 59KB/64KB](https://img.shields.io/badge/flash-59%2F64%20KB-orange)

本项目是开源项目 [WilliTourt/PixPill](https://github.com/WilliTourt/PixPill) 的低成本复刻：重新设计硬件电路
（PY32F030 替代 STM32C011、SC7A20H 替代 BMA530、C8724QP 替代 IS31FL3736），并用纯 C 重写全部固件。
算法核心与硬件解耦，可在 PC 上直接编译自测。

**相关链接**

- 立创开源硬件工程：链接待补（发布后替换；项目介绍草稿见 [`docs/立创开源硬件-项目介绍.md`](docs/立创开源硬件-项目介绍.md)）
- 外壳 3D 模型：本仓库 [`mechanical/`](mechanical/) 目录（SolidWorks / STL）
- 发布与写作大纲：[`docs/发布大纲-四平台.md`](docs/发布大纲-四平台.md)

## 功能特性

- **七种玩法**：沙 · 液 · 烛火 · 蛇 · 方块 · 骰子 · 生命，循环切换；关机保存当前模式，开机恢复；
- **倾斜控制重力**：沙/液/烛火随姿态流动，烛火仅感应竖直方向换向；
- **双阈值手势**：轻摇 4 次 = 应用内操作（开始/重掷/重播），重摇 8 次 = 切换模式，操作与切换互不冲突；
- **灰度显示**：96 LED 8-bit PWM，编译期 gamma 映射表，最大亮度可宏配置；
- **低功耗**：静止 22 s 自动关机 → nPM1100 ship 断电（<1 µA）；ship 失败软件兜底（ERR 提示 + 双唤醒休眠）；
- **充电管理**：Type-C 充电动画，16 位滑动窗口滤波消除充满抖动；
- **可靠性**：IWDG 看门狗防卡死，重力读取失败自动重初始化；
- **可移植算法核心**：`software/sim/` 纯 C 模拟引擎零 HAL 依赖，宿主自测回归。

## 仓库结构

```
.
├── hardware/     EasyEDA 导出：原理图 PDF、PCB 各层图、Gerber、网表、贴片坐标 + 器件数据手册
├── mechanical/   外壳 3D 模型（SolidWorks .SLDPRT/.SLDASM、.STL）
├── software/     固件工程（CMake + 裸机 C）
│   ├── App/      sys（主流程/状态机/配置）· core（模式引擎/手势/动画）· port（显示/重力/电源/存储）
│   ├── BSP/      LibDriver 风格芯片驱动：SC7A20H / C8724 / nPM1100（已去除原包 .git，作为普通目录纳入）
│   ├── User/     HAL 接口层：main、i2c、spi、uart、driver_*_interface
│   ├── Drivers/  厂商 PY32F0xx HAL + CMSIS（只读第三方）
│   ├── sim/      L1 可移植纯 C 算法核心（沙/液/蛇/骰子/方块/生命/烛火）+ 宿主自测入口
│   ├── test/     宿主机单元测试（不参与固件构建）
│   ├── cmake/    工具链文件与链接脚本
│   ├── tools/    vendored OpenOCD 0.12（已精简：仅 CMSIS-DAP + py32f030）
│   └── AGENTS.md 开发约定、踩坑记录与完整验证命令
├── docs/         发布与设计文档（立创项目介绍、四平台发布大纲等）
├── README.md     本文件
└── LICENSE / LICENSE-HARDWARE.md
```

> 固件工程的开发约定与详细踩坑记录见 [`software/AGENTS.md`](software/AGENTS.md)，
> 阶段计划见 [`software/工作计划.md`](software/工作计划.md)，算法移植方案见
> [`software/sim/PixPill算法移植方案.md`](software/sim/PixPill算法移植方案.md)。

## 硬件要求

| 器件 | 型号 | 说明 |
| --- | --- | --- |
| 主控 | PY32F030F28U6 | Cortex-M0+，48 MHz，64 KB Flash / 8 KB RAM |
| 加速度计 | SC7A20H | I²C，地址 0x19（SDO 接 3V0） |
| LED 驱动 | C8724QP | 12×8 = 96 LED，8-bit PWM，SPI 帧协议（只写、无硬件 CS） |
| PMIC | nPM1100 | 充电 + ship 模式，QFN 封装 |
| 电池 | 90 mAh 锂电 | USB Type-C 充电 |
| 按键 | SW1 | 接 nPM1100 SHPHLD，硬件唤醒 |

### 引脚映射

| MCU 引脚 | 功能 | 说明 |
| --- | --- | --- |
| PA0 | SPI2 SCK → C8724QP CLK | 6 MHz，Mode 0，无 CS |
| PA4 | SPI2 MOSI → C8724QP DIN | 同上 |
| PA2 | I2C1 SDA → SC7A20H | 开漏，100 kHz |
| PA3 | I2C1 SCL → SC7A20H | 开漏，100 kHz |
| PA1 | 外部中断 ← SC7A20H INT1 | 运动唤醒预留（未启用） |
| PA6 | 输入 ← nPM1100 CHG | 充电状态（内部上拉 + 软件滤波） |
| PA12 | 输入 ← nPM1100 ERR | 故障状态（内部上拉） |
| PA7 | 输出 → nPM1100 SHPACT | ship 模式触发 |
| PB6 / PB7 | USART1 TX / RX | 调试串口 115200 8N1 |
| PF2 | NRST | 100 nF 复位电容 |
| PF4 | BOOT0 | 10 kΩ 下拉 |

> 完整原理图/PCB 见硬件工程目录 [`hardware/`](hardware/) 与立创工程；本表与硬件原理图一致，改版时请同步核对。

## 快速开始

### 环境

- CMake ≥ 3.21、Ninja、arm-none-eabi-gcc（需在 `PATH` 中，工程使用 `cmake/arm-none-eabi.cmake` 工具链文件）；
- 烧录：DAPLink / CMSIS-DAP v2 调试器 + 本仓库 vendored OpenOCD（`software/tools/openocd-0.12.0/bin/openocd.exe`）。

### 构建

在仓库根目录执行：

```sh
cd software
cmake --preset py32f030f28u6     # 配置到 build/（Ninja，RelWithDebInfo）
cmake --build build              # -> build/pixpill.elf .hex .bin .map
```

### 烧录

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File software/.vscode/flash.ps1 -Build
```

脚本使用 vendored OpenOCD + `interface/cmsis-dap.cfg` + `target/py32f030.cfg` 烧录
`software/build/pixpill.hex`，校验并复位运行。也可用 VS Code 任务 "PY32: Flash" 或状态栏 "Flash PY32" 按钮。

### 串口调试

USART1，**115200 8N1**，TX = PB6 / RX = PB7。开机可观察：

```
[pwr] init ok (charging=0, fault=0)
[sim] t=0 state=0 sx=0 sy=0
...
```

## 使用说明

| 操作 | 效果 |
| --- | --- |
| 插 USB / 按 SW1 | 开机（MANGO 滚动动画） |
| 倾斜 | 沙/液/烛火流动方向跟随重力；烛火竖直换向 |
| 轻摇 4 次 | 蛇/方块开始一局；骰子重掷；生命更换种子；蜡烛吹熄/复燃 |
| 重摇 8 次 | 切换模式（沙 → 液 → 烛火 → 蛇 → 方块 → 骰子 → 生命 → 沙） |
| 静止 22 s | 关机动画 → ship 断电 |
| 插 Type-C | 充电动画 4 s，充满自动停止 |

模式细节（蛇/方块）：

- 蛇：倾斜控制转向，400 ms 走一格、吃食物提速；撞墙/撞己死亡 → 分数 2 s → 待机，轻摇重开；
- 方块：左右倾斜 = 左右移动，下倾 = 下落，上倾 = 旋转；消行整行闪烁后塌落；堆顶结束 → 分数，轻摇重开；
- 生命：半秒一代，自动重播新种子（灭绝/停滞），轻摇换种子。

## 固件架构

```
L4  sys   pill_app / pill_fsm（状态机：BOOT → RUNNING → SHUTDOWN → ship，ERR 最高优先级）
L3  core  pill_sim（7 模式引擎封装）/ pill_shake（双阈值手势）/ pill_anim（动画）
L2  port  pill_render（统一 cells[96] 显示总线 → C8724）/ pill_gravity（加速度 → 等效 LSB）
           / pill_gamma（编译期亮度映射）/ pill_power（电源状态）/ pill_persist（模式保存）
L1  sim   纯 C 算法核心：liquid/sand/candle/snake/tetris/dice/life + geometry/digits/inv_sqrt
```

设计要点：

- **统一显示总线** `cells[96]`：沙（cell 数组）、液（密度场压缩）、动画（位图）三方输出归一，渲染层只维护一份坐标映射；
- **算法核心零 HAL**：`software/sim/` 不包含任何板级头文件，时间以 `now_ms` 注入、IO 走输出参数，宿主编译即可自测；
- **模式生命周期**：资源进入模式时申请、退出时销毁，避免 7 模式常驻耗尽 8 KB RAM；
- **手势与操纵正交**：操纵死区（4096 LSB ≈14°）远低于摇动阈值（10000 LSB），倾斜操纵与摇动切换互不干扰。

## 宿主自测

算法核心与手势/动画逻辑均为纯 C，可在 PC 上直接编译回归（无需硬件）。以下命令从 `software/` 目录执行：

```sh
cd software

# 1. 七种模拟 + 几何/数字核心全链路
(cd sim && cc -std=c99 -Wall -Wextra liquid_sim.c sand_sim.c snake_sim.c dice_sim.c tetris_sim.c life_sim.c candle_sim.c pill_geometry.c pill_digits.c inv_sqrt.c example_host.c -o example_host -lm && ./example_host)

# 2. 摇动手势双阈值检测
cc -std=c99 -Wall -Wextra test/pill_shake_host_test.c App/core/pill_shake.c -I App/core -I App/sys -o test/pill_shake_host_test && ./test/pill_shake_host_test

# 3. 模式生命周期（创建/销毁无泄漏）
cc -std=c99 -Wall -Wextra test/pill_sim_lifecycle_host_test.c App/core/pill_sim.c sim/liquid_sim.c sim/sand_sim.c sim/snake_sim.c sim/dice_sim.c sim/tetris_sim.c sim/life_sim.c sim/candle_sim.c sim/pill_geometry.c sim/pill_digits.c sim/inv_sqrt.c -I App/core -I App/sys -I App/port -I sim -o test/pill_sim_lifecycle_host_test && ./test/pill_sim_lifecycle_host_test

# 4. 骰子布局 + 方块消行逻辑
cc -std=c99 -Wall -Wextra test/dice_tetris_host_test.c sim/dice_sim.c sim/tetris_sim.c sim/pill_digits.c -I sim -o test/dice_tetris_host_test && ./test/dice_tetris_host_test

# 5. ERR 故障动画渲染
cc -std=c99 -Wall -Wextra test/pill_error_animation_host_test.c App/core/pill_anim.c App/core/pill_anim_data.c sim/pill_geometry.c -I App/core -I App/sys -I sim -o test/pill_error_animation_host_test && ./test/pill_error_animation_host_test

# 6. 编译期 gamma 映射表
cc -std=c99 -Wall -Wextra test/pill_gamma_host_test.c App/port/pill_gamma.c -I App/port -I App/sys -I sim -o test/pill_gamma_host_test && ./test/pill_gamma_host_test
```

全部退出码为 0 即通过。完整清单与命令也见 [`software/AGENTS.md`](software/AGENTS.md)。

## 功耗

| 状态 | 电流 | 说明 |
| --- | --- | --- |
| 真船运（关机） | < 1 µA | nPM1100 ship 460 nA + 系统漏电 |
| 故障兜底休眠 | 15~25 µA | ship 失败软件兜底态（ERR 屏 + 双唤醒） |
| 运行（点亮） | ~12 mA | 一次完整唤醒周期约 0.12 mAh |

固件占用（当前 arm-none-eabi-gcc 16.1 实测）：Flash ≈ 59 KB（90%），RAM ≈ 2.0 KB（25%）。

## Roadmap / 待办

- [ ] SC7A20H 运动唤醒 + USB 充电唤醒实现（故障兜底 ERR 屏已实现，双唤醒尚待实现）
- [ ] C8724QP 休眠电流实测（规格书 ~250 µA）
- [ ] 量产参数定标：静止关机恢复 22 s、摇动阈值标定
- [ ] 可选：液体算法整数化（省软浮点）

## 许可证与致谢

- 固件与工具代码：MIT，见 [LICENSE](LICENSE)；
- 硬件设计文件与 3D 模型：CC BY-SA 4.0，见 [LICENSE-HARDWARE.md](LICENSE-HARDWARE.md)；
- 算法与交互设计参考 [WilliTourt/PixPill](https://github.com/WilliTourt/PixPill)（原版固件为 C++/STM32C0）；
- 感谢普冉 PY32、Nordic nPM1100、LibDriver 范式等开源工具与文档作者。
