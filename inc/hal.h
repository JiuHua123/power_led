/**
 * @file hal.h
 * @brief 硬件抽象层（HAL）：上层的业务代码只通过这组接口碰硬件。
 *
 * 移植到真实 MCU 时，只需要按这份头文件重新实现 .c：
 *   - 时间：SysTick / RTC
 *   - 电池采样：ADC + 分压
 *   - 充电器检测：USB 插入检测脚
 *   - 电源键：GPIO（带消抖）
 *   - LED：5 路 PWM（0..500）
 * PC 模拟器里的实现在 src/hal_mock.c。
 */
#ifndef HAL_H
#define HAL_H

#include <stdbool.h>
#include <stdint.h>

/** LED 通道数：LED1..LED5。 */
#define LED_COUNT 5

/** PWM 满占空比，规格书要求 0..500。 */
#define LED_PWM_MAX 500

/** 单调递增的毫秒时钟，允许 32 位回绕（约 49 天）。 */
uint32_t hal_millis(void);

/**
 * 读电池端电压（mV）。
 * @return true 读取成功；false 本次 ADC 采样失败（上层会沿用上一次有效值）。
 */
bool hal_battery_read_mv(uint16_t *mv);

/** 充电器（USB）是否插入。 */
bool hal_charger_present(void);

/** 电源键当前是否按下（低层已消抖）。 */
bool hal_power_key_down(void);

/**
 * 设置第 ch 路 LED 的 PWM 占空比。
 * @param ch  0..LED_COUNT-1，对应 LED1..LED5
 * @param duty 0..LED_PWM_MAX，超出会被底层截断
 */
void hal_led_set_pwm(uint8_t ch, uint16_t duty);

/** 调试日志。真实固件可以留空，PC 上打印到 stderr。 */
void hal_log(const char *msg);

#endif /* HAL_H */
