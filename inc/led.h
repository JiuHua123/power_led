/**
 * @file led.h
 * @brief 5 路 LED 的效果引擎：只负责“当前这个模式 + 电量 + 时间”该输出什么 PWM。
 *
 * 规格书里的几种灯效都在这里：
 *   - 充电：LED1..5 随电压逐级点亮，满电 5 颗常亮
 *   - 放电：5 通道 0..500 亮度条，<20% 以 PWM 125 闪烁
 *   - 待机：5 颗一起缓慢呼吸
 *   - 关机看电量：稳定亮度条（不闪）
 */
#ifndef LED_H
#define LED_H

#include <stdbool.h>
#include <stdint.h>

#include "hal.h"

typedef enum {
    LED_MODE_OFF = 0,  /**< 全灭 */
    LED_MODE_CHARGE,   /**< 充电指示（边充边放时优先） */
    LED_MODE_DISCHARGE,/**< 开机放电：PWM 亮度条 */
    LED_MODE_BREATH,   /**< 待机呼吸 */
    LED_MODE_GAUGE     /**< 关机单击看电量：稳定亮度条 */
} led_mode_t;

/** 清空输出并熄灭所有灯。 */
void led_init(void);

/**
 * 计算并输出一帧灯效。内部有缓存，PWM 没变化时不会重复写 HAL。
 * @param mode  显示模式
 * @param percent 0..100 电量
 * @param full  充电器已充满（仅 CHARGE 模式使用）
 * @param now_ms 当前毫秒时钟，用于闪烁/呼吸相位
 */
void led_update(led_mode_t mode, uint8_t percent, bool full, uint32_t now_ms);

/** 读取上一帧的 5 路 PWM，主要给 PC 界面和测试用。 */
void led_get_channels(uint16_t out[LED_COUNT]);

/** 模式英文/中文名，界面与日志用。 */
const char *led_mode_name(led_mode_t mode);

#endif /* LED_H */
