/**
 * @file      pill_persist.c
 * @brief     关机模式存档适配层源文件（内部 flash 末页读写）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-19
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/19  <td>1.0.0    <td>PixPill  <td>first upload（关机保存当前模式 / 开机恢复上次模式，flash 末页存档）
 * </table>
 */

/*
 * pill_persist.c — L2 硬件适配层，系统唯一写内部 flash 的模块。
 *
 * 存档格式（flash 最后一页 PILL_PERSIST_FLASH_ADDR，PY32F030 页 = 128B）：
 *   word0 = PILL_PERSIST_MAGIC（魔数 "PPM1"：无存档/损坏判据，空页 0xFF 不匹配）
 *   word1 = 模式枚举值（pill_mode_t）
 *   word2 = ~模式枚举值（反码伴随校验：word1 单字位翻转可检出）
 *   其余  = 0xFF（HAL 为整页编程接口，缓冲其余部分按已擦除值填 0xFF）
 * 写流程：HAL_FLASH_Unlock → 擦本页 → 整页编程 → HAL_FLASH_Lock → 回读校验。
 *
 * 时序与安全：
 *   - 擦/写典型几 ms，远小于 IWDG 超时（~2.7s，PILL_WDT_RELOAD=400）——
 *     保存期间不喂狗无风险；
 *   - 单 bank flash 擦写期间取指由总线 stall，HAL 阻塞接口内自等待；
 *     擦除等待期中断照常服务，仅编程缓冲填充段短暂关中断（HAL 内部）；
 *   - 存档发生在进 SHUTDOWN 时，其后还有 600ms 关机动画才发船运 —— 正常
 *     掉电时保存早已完成；极端写到一半掉电 → 魔数/反码校验失败 → 下次
 *     开机用默认模式，数据不带病。
 *
 * 烧录兼容：标准 flash.ps1（program <hex> verify）只擦 hex 镜像覆盖的页，
 * 末页不在镜像内 —— 重烧固件不清存档（手工整片擦除除外）。
 */
#include "pill_persist.h"
#include "pill_config.h" /* PILL_PERSIST_FLASH_ADDR / PILL_PERSIST_MAGIC / PILL_LOG */
#include "main.h"        /* HAL_FLASH_*（py32f0xx_hal_conf.h 已开 HAL_FLASH_MODULE_ENABLED） */

/** @brief 页编程 RAM 缓冲（HAL 整页 128B 编程的源缓冲；静态分配避开小栈） */
static uint32_t s_page_buf[32];

/**
 * @brief      读存档页三字并校验（魔数 + 反码伴随 + 模式范围）
 * @param[out] *mode 校验通过时输出模式值（调用方保证非 NULL）
 * @return     0 有效存档；1 无存档（空页）或损坏
 */
static uint8_t persist_read(uint32_t *mode)
{
    const uint32_t magic = *(const uint32_t *)PILL_PERSIST_FLASH_ADDR;
    const uint32_t word1 = *(const uint32_t *)(PILL_PERSIST_FLASH_ADDR + 4u);
    const uint32_t word2 = *(const uint32_t *)(PILL_PERSIST_FLASH_ADDR + 8u);

    if (magic != PILL_PERSIST_MAGIC)
    {
        return 1u; /* 空页（全 0xFF）或写坏 */
    }
    if (word2 != ~word1)
    {
        return 1u; /* 反码伴随校验失败：word1 写坏/位翻转 */
    }
    if (word1 >= (uint32_t)PILL_MODE_COUNT)
    {
        return 1u; /* 模式值越界 */
    }
    *mode = word1;
    return 0u;
}

/**
 * @brief      保存模式到 flash 末页（关机路径调用，幂等省擦写）
 * @param[in]  mode 要保存的模式
 * @return     0 成功（含已是存档值的空操作）；1 失败（已 PILL_LOG）
 * @note 失败不阻断调用方流程（关机照常走，最坏下次开机回默认模式）。
 */
uint8_t pill_persist_save_mode(pill_mode_t mode)
{
    FLASH_EraseInitTypeDef er;
    uint32_t page_err = 0xFFFFFFFFu;
    uint32_t cur      = 0u;
    uint32_t i;

    if ((uint32_t)mode >= (uint32_t)PILL_MODE_COUNT)
    {
        PILL_LOG("[persist] save: bad mode %d\r\n", (int)mode);
        return 1u;
    }

    /* 幂等：存档已是本模式 → 免擦写（无谓的一关机一擦会白耗页寿命） */
    if ((persist_read(&cur) == 0u) && (cur == (uint32_t)mode))
    {
        return 0u;
    }

    for (i = 0u; i < 32u; i++)
    {
        s_page_buf[i] = 0xFFFFFFFFu;
    }
    s_page_buf[0] = PILL_PERSIST_MAGIC;
    s_page_buf[1] = (uint32_t)mode;
    s_page_buf[2] = ~((uint32_t)mode);

    if (HAL_FLASH_Unlock() != HAL_OK)
    {
        PILL_LOG("[persist] save: unlock fail\r\n");
        return 1u;
    }

    er.TypeErase     = FLASH_TYPEERASE_PAGEERASE;
    er.PageAddress   = PILL_PERSIST_FLASH_ADDR;
    er.NbPages       = 1u;
    er.SectorAddress = 0u; /* 页擦除分支不读，显式清零防未初始化告警 */
    er.NbSectors     = 0u;

    if (HAL_FLASH_Erase(&er, &page_err) != HAL_OK)
    {
        (void)HAL_FLASH_Lock();
        PILL_LOG("[persist] save: erase fail (page_err=0x%08x)\r\n", (unsigned)page_err);
        return 1u;
    }
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_PAGE, PILL_PERSIST_FLASH_ADDR, s_page_buf) != HAL_OK)
    {
        (void)HAL_FLASH_Lock();
        PILL_LOG("[persist] save: program fail\r\n");
        return 1u;
    }
    (void)HAL_FLASH_Lock();

    if ((persist_read(&cur) != 0u) || (cur != (uint32_t)mode))
    {
        PILL_LOG("[persist] save: verify fail\r\n");
        return 1u;
    }
    PILL_LOG("[persist] mode %d saved\r\n", (int)mode);
    return 0u;
}

/**
 * @brief      读取上次关机保存的模式（开机路径调用）
 * @param      无
 * @return     存档模式；无存档/损坏返回 PILL_MODE_COUNT 哨兵（调用方保持默认）
 */
pill_mode_t pill_persist_load_mode(void)
{
    uint32_t mode = 0u;

    if (persist_read(&mode) != 0u)
    {
        return PILL_MODE_COUNT;
    }
    return (pill_mode_t)mode;
}
