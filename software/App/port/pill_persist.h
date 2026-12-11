/**
 * @file      pill_persist.h
 * @brief     关机模式存档适配层头文件（内部 flash 末页读写：关机保存 / 开机恢复）
 * @version   1.0.0
 * @author    PixPill
 * @date      2026-10-19
 *
 * <h3>history</h3>
 * <table>
 * <tr><th>Date        <th>Version  <th>Author   <th>Description
 * <tr><td>2026/10/19  <td>1.0.0    <td>PixPill  <td>first upload（用户需求：关机时保存当前模式，开机时恢复上次模式）
 * </table>
 */

/*
 * pill_persist.h — L2 硬件适配层，系统唯一写内部 flash 的模块（规则 R4 思路：
 * HAL 依赖收敛在 port 层，上层只看模式存档语义）。
 *
 * 存档位置：flash 最后一页 PILL_PERSIST_FLASH_ADDR（64K 尾部 128B，固件
 * ~57KB 远未占用；链接脚本有 _eflash 越界 ASSERT 双保险）。
 * 存档格式（见 pill_persist.c 头注释）：魔数 + 模式值 + 模式值反码三字校验。
 * 调用关系：
 *   - 保存：pill_fsm 进 SHUTDOWN（静止到期）时调 save，关机动画 600ms 后才
 *     船运 —— 保存早已完成，掉电不会写一半；
 *   - 恢复：pill_app 开机 pill_sim_init 成功后调 load，非 COUNT 则
 *     pill_sim_set_mode 切到存档模式；无存档/损坏保持 PILL_DEFAULT_MODE。
 */
#ifndef APP_PILL_PERSIST_H
#define APP_PILL_PERSIST_H

#include <stdint.h>
#include "pill_sim.h" /* pill_mode_t / PILL_MODE_COUNT */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief      保存当前模式到 flash 末页（关机路径调用）
 * @param[in]  mode 要保存的模式
 * @return     0 成功（含存档已是本模式的免擦写空操作）；1 失败（已 PILL_LOG）
 * @note 幂等省擦写：存档已是本模式时不擦不写（flash 页擦写寿命 ~10k 次量级，
 *       无谓的每关机一擦会白耗）；失败不阻断关机（下次开机回默认模式而已）。
 */
uint8_t pill_persist_save_mode(pill_mode_t mode);

/**
 * @brief      读取上次关机保存的模式（开机路径调用）
 * @param      无
 * @return     存档模式（0..PILL_MODE_COUNT-1）；无存档/损坏返回 PILL_MODE_COUNT
 *             哨兵 —— 调用方收到哨兵即保持 PILL_DEFAULT_MODE，不区分空页与损坏
 * @note 全新芯片 flash 空页为 0xFF，魔数不匹配即判无存档，首次开机无需预置。
 */
pill_mode_t pill_persist_load_mode(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_PILL_PERSIST_H */
