/**
 * @file hal_sim.h
 * @brief PC 模拟专用接口：控制“虚拟硬件”，不属于真实固件 HAL。
 */
#ifndef HAL_SIM_H
#define HAL_SIM_H

#include <stdbool.h>
#include <stdint.h>

#include "hal.h"

/** 初始化虚拟电池、按键、PWM 状态。 */
void hal_sim_init(void);

/** 主循环调用：推进虚拟电池电量、处理按键自动松开。 */
void hal_sim_update(uint32_t now_ms);

/** 把模拟时钟的“上次更新时间”设为 now_ms（自动演示用虚拟时间时调用）。 */
void hal_sim_reset_clock(uint32_t now_ms);

/** 直接设置电池真实 SOC（0..100），用于快速跳到某个电量演示。 */
void hal_sim_set_soc(int percent);
int hal_sim_get_soc(void);

/** 插拔充电器。 */
void hal_sim_set_charger(bool plugged);

/** 设置系统负载（开机/待机为 true，关机为 false），影响放电速度。 */
void hal_sim_set_load(bool on);

/** 充电/放电速度，单位 %/秒，默认 4.0 和 1.5。 */
void hal_sim_set_rates(double charge_pct_per_s, double discharge_pct_per_s);

/** 直接设置电源键按下/松开（自动演示用）。 */
void hal_sim_key_set(bool down);

/** 模拟按下电源键 hold_ms 后自动松开（单击用 200）。 */
void hal_sim_key_click(uint32_t hold_ms);

/** 同 hal_sim_key_click，语义上表示长按（如 2500ms）。 */
void hal_sim_key_hold(uint32_t hold_ms);

/** 读回当前 5 路 PWM，供界面显示。 */
void hal_sim_get_pwm(uint16_t out[LED_COUNT]);

#endif /* HAL_SIM_H */
