/**
 * @file      npm1100.c
 * @brief     nPM1100 电源管理芯片板级支持源文件（IO 初始化与电源事件判断）
 * @version   1.2.0
 * @author    PixPill
 * @date      2026-10-16
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/08  <td>1.0.0    <td>PixPill  <td>first upload（GPIO 初始化 + 边沿事件 + 船运序列）
 * <tr><td>2026/10/16  <td>1.1.0    <td>PixPill  <td>船运失败返回前恢复 SHPACT 低电平（撤销激活，防运行中 VBUS 塌落被意外断电）
 * <tr><td>2026/10/16  <td>1.2.0    <td>PixPill  <td>代码整理：npm1100_poll_events 边沿机制与初始化 printf 裁剪（原码注释保留可恢复，日志上移 App pill_power_init）
 * </table>
 */

/*
 * npm1100.c — nPM1100 板级支持，按需求直调 HAL（不做 interface 解耦）
 *
 * 引脚映射证据链：
 *   网表 hardware/Netlist_Schematic1_2026-10-06.tel
 *     'CHG' ; U3.8  U6.2      'ERR' ; U3.10 U6.5      'PA7' ; U3.6 U6.3
 *   EasyEDA 符号 PY32F030F28U6TR（与网表 15+ 处交叉吻合，如 pin16=PA0=CLK、
 *   pin7/8=PA13/PA14=SWDIO/SWCLK、pin3=PA7=SHPACT）
 *     pin2 = PA6 → CHG        pin5 = PA12 → ERR       pin3 = PA7 → SHPACT
 *
 * GPIO 配置依据（nPM1100 手册 §6.2.9）：
 *   CHG/ERR 激活时灌 5mA、禁用时高阻，手册建议主机侧“弱上拉”；
 *   本板两网络无外部电阻 → MCU 内部上拉（GPIO_PULLUP）即为该弱上拉。
 */
#include "main.h"
#include "npm1100.h"
/* 原 <stdio.h>：仅为初始化 printf 日志服务；2026-10-16 该日志上移 App 层
   pill_power_init（PILL_LOG 统一门控）后本模块不再打印。恢复 = 放开下行： */
/* #include <stdio.h> */

/* ===================== 引脚映射（本板实证，见文件头证据链） ===================== */
#define NPM1100_CHG_PORT      GPIOA
#define NPM1100_CHG_PIN       GPIO_PIN_6   /**< PA6：充电指示（低=充电中） */
#define NPM1100_ERR_PORT      GPIOA
#define NPM1100_ERR_PIN       GPIO_PIN_12  /**< PA12：充电故障（低=故障） */
#define NPM1100_SHPACT_PORT   GPIOA
#define NPM1100_SHPACT_PIN    GPIO_PIN_7   /**< PA7：船运模式激活（高有效，nPM 侧内部下拉） */

/* ---- 原边沿检测基准变量（2026-10-16 代码整理裁剪：唯一使用者为
       npm1100_poll_events，而其全仓零调用者；原注释为“规则 R5：状态私有”，
       变量注释为“上次轮询的充电/故障状态”。恢复 = 放开下面两行，
       并恢复 npm1100_init 内基准赋值与 npm1100_poll_events） ----
static uint8_t s_charging_prev;
static uint8_t s_fault_prev;
---- 恢复区结束 ---- */

/**
 * @brief  读取充电状态（低电平 = 充电中）
 * @return 0 未充电 / 1 充电中
 */
static uint8_t read_charging(void)
{
    return (HAL_GPIO_ReadPin(NPM1100_CHG_PORT, NPM1100_CHG_PIN) == GPIO_PIN_RESET) ? 1u : 0u;
}

/**
 * @brief  读取故障状态（低电平 = 故障）
 * @return 0 无故障 / 1 故障中
 */
static uint8_t read_fault(void)
{
    return (HAL_GPIO_ReadPin(NPM1100_ERR_PORT, NPM1100_ERR_PIN) == GPIO_PIN_RESET) ? 1u : 0u;
}

uint8_t npm1100_init(void)
{
    GPIO_InitTypeDef gpio_init = {0};

    /* 全部三个引脚都在 GPIOA（PA6/PA12/PA7） */
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* SHPACT：先写 ODR 低再切换为输出，避免模式切换瞬间出现高脉冲 */
    HAL_GPIO_WritePin(NPM1100_SHPACT_PORT, NPM1100_SHPACT_PIN, GPIO_PIN_RESET);

    /* CHG / ERR：上拉输入（手册 §6.2.9 要求的弱上拉，板上无外部电阻） */
    gpio_init.Pin   = NPM1100_CHG_PIN | NPM1100_ERR_PIN;
    gpio_init.Mode  = GPIO_MODE_INPUT;
    gpio_init.Pull  = GPIO_PULLUP;
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio_init);

    /* SHPACT：推挽输出、初始低（nPM 侧另有 500kΩ 内部下拉兜底） */
    gpio_init.Pin   = NPM1100_SHPACT_PIN;
    gpio_init.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pull  = GPIO_NOPULL;
    gpio_init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(NPM1100_SHPACT_PORT, &gpio_init);

    /* ---- 原边沿基准 + 初始化日志（2026-10-16 代码整理裁剪；原行内注释为
       “以当前电平作为边沿检测基准（上电即插着 USB 时不误报事件）”，日志原受
       NPM1100_DEBUG_LOG 门控）。恢复方法：放开下面代码，并恢复 s_charging_prev/
       s_fault_prev 定义、npm1100_poll_events 与 <stdio.h>；初始化日志现已上移
       App 层 pill_power_init（PILL_LOG 统一门控）） ----
    s_charging_prev = read_charging();
    s_fault_prev    = read_fault();
    printf("[nPM1100] init ok (charging=%u, fault=%u)\r\n",
           (unsigned)s_charging_prev, (unsigned)s_fault_prev);
    ---- 恢复区结束 ---- */
    return 0;
}

uint8_t npm1100_is_charging(void)
{
    return read_charging();
}

uint8_t npm1100_is_fault(void)
{
    return read_fault();
}

/* ---- 原 npm1100_poll_events（2026-10-16 代码整理裁剪：全仓零调用者 —— fsm 改用
   pill_power_state() 电平 + 自身 s_was_charging 做充电边沿、FAULT 电平驱动 ERR 覆盖层。
   恢复方法：放开本函数，并恢复 s_charging_prev/s_fault_prev、NPM1100_EVT_*、
   头文件声明与上面 init 内基准赋值） ----
uint8_t npm1100_poll_events(void)
{
    uint8_t events   = NPM1100_EVT_NONE;
    uint8_t charging = read_charging();
    uint8_t fault    = read_fault();

    if (charging != s_charging_prev)
    {
        events |= (charging != 0u) ? NPM1100_EVT_CHARGE_ON : NPM1100_EVT_CHARGE_OFF;
        s_charging_prev = charging;
    }
    if (fault != s_fault_prev)
    {
        events |= (fault != 0u) ? NPM1100_EVT_FAULT_ON : NPM1100_EVT_FAULT_OFF;
        s_fault_prev = fault;
    }
    return events;
}
---- 恢复区结束 ---- */

void npm1100_enter_ship_mode(void)
{
    /*
     * 船运序列（沿用原版固件 cpp_main enterSleep）：
     *   SHPACT 低 100ms → 拉高保持；手册要求高电平 ≥ tactiveToShip(200ms)，
     *   且仅在 VBUS 断开、SHPHLD 保持高时生效（激活前 VBUS 需放电到 VBUSMIN 以下）。
     * 生效 → VOUTB 关断 → MCU 断电，本函数不返回；
     * 返回 → 船运未生效（焊点开路/VBUS 未放完等）：先把 SHPACT 恢复低电平撤销
     * 激活（防止设备继续运行期间 VBUS 塌落被 nPM 意外断电），再返回调用方转入
     * ERR 警示。原调用方“未生效 → for(;;) STOP”兜底因 2026-10-15 真机死锁
     * （不运行/不断电/无法烧录，只能拔电池）已移除，见功能扩展文档。
     */
    HAL_GPIO_WritePin(NPM1100_SHPACT_PORT, NPM1100_SHPACT_PIN, GPIO_PIN_RESET);
    HAL_Delay(100);
    HAL_GPIO_WritePin(NPM1100_SHPACT_PORT, NPM1100_SHPACT_PIN, GPIO_PIN_SET);
    HAL_Delay(1000);
    HAL_GPIO_WritePin(NPM1100_SHPACT_PORT, NPM1100_SHPACT_PIN, GPIO_PIN_RESET); /* 未生效：撤销激活（生效则此处已断电不可达） */
}
