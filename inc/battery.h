/**
 * @file battery.h
 * @brief 电池电压采集、滤波、电量估算，以及充电/满电状态判断。
 *
 */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool charger_present; /**< USB 插入 */
    bool charging;        /**< 插着 USB 且未充满 */
    bool full;            /**< 插着 USB 且电量 >= 99% */
    uint16_t voltage_mv;  /**< 滤波后的电池端电压 */
    uint8_t percent;      /**< 0..100，由电压查表估算 */
} battery_status_t;

/** 初始化并立即采第一个样本。 */
void battery_init(uint32_t now_ms);

/** 周期调用（建议 10..50ms 一次）；内部每 100ms 采一次 ADC 并做 8 点平均。 */
void battery_update(uint32_t now_ms);

/** 只读访问最近一次计算结果。 */
const battery_status_t *battery_get(void);

/** 电量百分比 -> 开路电压（查表 + 线性插值），供模拟电池和测试复用。 */
uint16_t battery_ocv_mv(uint8_t percent);

/** 开路电压 -> 电量百分比（查表 + 线性插值）。 */
uint8_t battery_mv_to_percent(uint16_t mv);

/** 把检测/估算状态清回初始值（上电、换电池、测试用）。 */
void battery_reset(void);

#endif /* BATTERY_H */
