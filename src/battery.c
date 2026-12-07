/**
 * @file battery.c
 * @brief 电池电压 -> 电量估算，充电器/满电状态判断。
 *
 */
#include "battery.h"

#include "hal.h"

#define SAMPLE_PERIOD_MS 100u
#define FILTER_LEN 8u

typedef struct {
    uint16_t mv;
    uint8_t pct;
} curve_point_t;

/**
 * 典型单节 Li-ion 开路电压曲线（带载/静置会略有差异）。
 * 注意顺序：电压从高到低，电量也从高到低。
 */
static const curve_point_t kCurve[] = {
    {4200, 100}, /* 4.20V 满电 */
    {4150, 90},
    {4080, 80},
    {4000, 70},
    {3930, 60},
    {3870, 50},
    {3810, 40},
    {3760, 30},
    {3700, 20},
    {3620, 10},
    {3520, 5},
    {3300, 0}, /* 3.30V 视为 0%，再低就要保护关机 */
};
#define CURVE_LEN (sizeof(kCurve) / sizeof(kCurve[0]))

static uint16_t s_samples[FILTER_LEN];
static uint8_t s_head;
static uint8_t s_count;
static uint32_t s_last_sample_ms;
static bool s_initialized;
static battery_status_t s_status;

static void recompute(void)
{
    if (s_count == 0) {
        return;
    }

    uint32_t sum = 0;
    for (uint8_t i = 0; i < s_count; ++i) {
        sum += s_samples[i];
    }
    uint16_t avg = (uint16_t)(sum / s_count);

    uint8_t pct = battery_mv_to_percent(avg);

    s_status.voltage_mv = avg;
    s_status.percent = pct;
    s_status.full = s_status.charger_present && pct >= 99u;
    s_status.charging = s_status.charger_present && !s_status.full;
}

void battery_reset(void)
{
    for (uint8_t i = 0; i < FILTER_LEN; ++i) {
        s_samples[i] = 0;
    }
    s_head = 0;
    s_count = 0;
    s_last_sample_ms = 0;
    s_initialized = false;
    s_status.charger_present = false;
    s_status.charging = false;
    s_status.full = false;
    s_status.voltage_mv = 0;
    s_status.percent = 0;
}

void battery_init(uint32_t now_ms)
{
    battery_reset();
    s_initialized = true;
    s_last_sample_ms = now_ms;

    uint16_t mv = 0;
    if (hal_battery_read_mv(&mv)) {
        s_samples[0] = mv;
        s_count = 1;
        s_head = 1;
    }
    s_status.charger_present = hal_charger_present();
    recompute();
}

void battery_update(uint32_t now_ms)
{
    if (!s_initialized) {
        battery_init(now_ms);
        return;
    }

    s_status.charger_present = hal_charger_present();

    if ((int32_t)(now_ms - s_last_sample_ms) >= (int32_t)SAMPLE_PERIOD_MS) {
        s_last_sample_ms = now_ms;

        uint16_t mv = 0;
        if (hal_battery_read_mv(&mv)) {
            s_samples[s_head] = mv;
            s_head = (uint8_t)((s_head + 1u) % FILTER_LEN);
            if (s_count < FILTER_LEN) {
                ++s_count;
            }
        }
        recompute();
    } else {
        /* 即使还没到采样点，也要让充电状态实时生效。 */
        s_status.full = s_status.charger_present && s_status.percent >= 99u;
        s_status.charging = s_status.charger_present && !s_status.full;
    }
}

const battery_status_t *battery_get(void)
{
    return &s_status;
}

uint16_t battery_ocv_mv(uint8_t percent)
{
    if (percent >= 100u) {
        return kCurve[0].mv;
    }
    if (percent == 0u) {
        return kCurve[CURVE_LEN - 1u].mv;
    }

    for (uint32_t i = 0; i + 1u < CURVE_LEN; ++i) {
        if (percent <= kCurve[i].pct && percent >= kCurve[i + 1u].pct) {
            uint32_t pct_span = (uint32_t)kCurve[i].pct - kCurve[i + 1u].pct;
            uint32_t mv_span = (uint32_t)kCurve[i].mv - kCurve[i + 1u].mv;
            uint32_t offset = (uint32_t)percent - kCurve[i + 1u].pct;
            return (uint16_t)(kCurve[i + 1u].mv + offset * mv_span / pct_span);
        }
    }
    return kCurve[CURVE_LEN - 1u].mv;
}

uint8_t battery_mv_to_percent(uint16_t mv)
{
    if (mv >= kCurve[0].mv) {
        return 100u;
    }
    if (mv <= kCurve[CURVE_LEN - 1u].mv) {
        return 0u;
    }

    for (uint32_t i = 0; i + 1u < CURVE_LEN; ++i) {
        if (mv <= kCurve[i].mv && mv >= kCurve[i + 1u].mv) {
            uint32_t mv_span = (uint32_t)kCurve[i].mv - kCurve[i + 1u].mv;
            uint32_t pct_span = (uint32_t)kCurve[i].pct - kCurve[i + 1u].pct;
            uint32_t offset = (uint32_t)mv - kCurve[i + 1u].mv;
            return (uint8_t)(kCurve[i + 1u].pct + offset * pct_span / mv_span);
        }
    }
    return 0u;
}
