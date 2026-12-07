/**
 * @file led.c
 * @brief 5 路 LED 效果计算。
 *
 * 所有亮度都是 0..500 的整数，不依赖浮点，方便直接搬到 MCU。
 */
#include "led.h"

#include <string.h>

#define LOW_BATTERY_PCT 20u
#define LOW_BATTERY_PWM 125u
#define BLINK_HALF_PERIOD_MS 500u
#define BREATH_PERIOD_MS 3000u

static uint16_t s_channels[LED_COUNT];
static uint16_t s_applied[LED_COUNT];
static bool s_initialized;

/** 把电量映射成一条连续的 5 段亮度条：100% 时 5 颗 500，50% 时 2 颗半。 */
static void bar_channels(uint8_t percent, uint16_t out[LED_COUNT])
{
    int32_t total = (int32_t)percent * 5; /* 0..500，每颗灯占 100 */

    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        int32_t q = total - (int32_t)i * 100;
        if (q < 0) {
            q = 0;
        }
        if (q > 100) {
            q = 100;
        }
        out[i] = (uint16_t)(q * LED_PWM_MAX / 100);
    }
}

/**
 * 缓慢呼吸曲线：三角波 + smoothstep，0 -> 500 -> 0，周期 3s。
 * 纯整数实现，不引入 sin()/libm。
 */
static uint16_t breath_value(uint32_t now_ms)
{
    uint32_t phase = now_ms % BREATH_PERIOD_MS;
    uint32_t tri; /* 0..1000 */

    if (phase < BREATH_PERIOD_MS / 2u) {
        tri = phase * 1000u / (BREATH_PERIOD_MS / 2u);
    } else {
        tri = (BREATH_PERIOD_MS - phase) * 1000u / (BREATH_PERIOD_MS / 2u);
    }

    /* 500 * t^2 * (3 - 2t), t = tri / 1000 */
    uint32_t value = tri * tri * (3000u - 2u * tri) / 2000000u;
    return (uint16_t)value;
}

static void compute_channels(led_mode_t mode, uint8_t percent, bool full,
                             uint32_t now_ms, uint16_t out[LED_COUNT])
{
    memset(out, 0, sizeof(uint16_t) * LED_COUNT);

    switch (mode) {
    case LED_MODE_CHARGE: {
        uint8_t lit;
        if (full || percent >= 100u) {
            lit = LED_COUNT;
        } else {
            /* 向上取整：1..20% 亮 1 颗，21..40% 亮 2 颗，依此类推。 */
            lit = (uint8_t)((percent + 19u) / 20u);
            if (lit == 0) {
                lit = 1; /* 插着充电器但电量极低时，至少给一颗“正在充”的反馈 */
            }
            if (lit > LED_COUNT) {
                lit = LED_COUNT;
            }
        }
        for (uint8_t i = 0; i < lit; ++i) {
            out[i] = LED_PWM_MAX;
        }
        break;
    }

    case LED_MODE_DISCHARGE:
        bar_channels(percent, out);
        if (percent < LOW_BATTERY_PCT) {
            /* 低于 20%：点亮的通道统一压到 PWM125，并以 1Hz 闪烁。 */
            for (uint8_t i = 0; i < LED_COUNT; ++i) {
                if (out[i] > 0) {
                    out[i] = LOW_BATTERY_PWM;
                }
            }
            if (((now_ms / BLINK_HALF_PERIOD_MS) & 1u) != 0u) {
                memset(out, 0, sizeof(uint16_t) * LED_COUNT);
            }
        }
        break;

    case LED_MODE_BREATH: {
        uint16_t v = breath_value(now_ms);
        for (uint8_t i = 0; i < LED_COUNT; ++i) {
            out[i] = v;
        }
        break;
    }

    case LED_MODE_GAUGE:
        /* 关机查看电量：稳定显示，方便读数，不闪烁。 */
        bar_channels(percent, out);
        break;

    case LED_MODE_OFF:
    default:
        break;
    }
}

static void apply_channels(const uint16_t out[LED_COUNT])
{
    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        if (!s_initialized || out[i] != s_applied[i]) {
            hal_led_set_pwm(i, out[i]);
            s_applied[i] = out[i];
        }
    }
    s_initialized = true;
}

void led_init(void)
{
    memset(s_channels, 0, sizeof(s_channels));
    memset(s_applied, 0, sizeof(s_applied));
    s_initialized = false;

    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        hal_led_set_pwm(i, 0);
        s_applied[i] = 0;
    }
    s_initialized = true;
}

void led_update(led_mode_t mode, uint8_t percent, bool full, uint32_t now_ms)
{
    if (percent > 100u) {
        percent = 100u;
    }

    compute_channels(mode, percent, full, now_ms, s_channels);
    apply_channels(s_channels);
}

void led_get_channels(uint16_t out[LED_COUNT])
{
    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        out[i] = s_channels[i];
    }
}

const char *led_mode_name(led_mode_t mode)
{
    switch (mode) {
    case LED_MODE_CHARGE:
        return "充电指示";
    case LED_MODE_DISCHARGE:
        return "放电亮度条";
    case LED_MODE_BREATH:
        return "待机呼吸";
    case LED_MODE_GAUGE:
        return "电量查看";
    case LED_MODE_OFF:
    default:
        return "全灭";
    }
}
