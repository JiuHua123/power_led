/**
 * @file hal_mock.c
 * @brief PC 上的虚拟硬件：电池模型、充电器、电源键、5 路 PWM。
 *
 * 电池模型很简单：
 *   - 充电器插入时 SOC 按 charge_rate 上升；
 *   - 系统有负载时 SOC 按 discharge_rate 下降；
 *   - 两端都有时两者相抵（模拟“边充边放”）；
 *   - 端电压直接取 SOC 对应的开路电压，再叠少量 ADC 噪声。
 *
 * 故意不模拟“充电抬压/负载压降”，因为本工程的电量估算只是电压查表，
 * 加上内阻压降会让 18% 在带载时读成 7%，演示效果反而失真。
 * 真机若用电压法，必须按电流补偿，或改用库仑计。
 */
#include "hal_sim.h"

#include <stdio.h>
#include <string.h>

#include "battery.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <time.h>
#endif

static bool s_initialized;
static bool s_charger;
static bool s_load;
static bool s_key_down;
static bool s_key_release_pending;
static uint32_t s_key_release_at_ms;
static uint32_t s_last_update_ms;
static double s_soc = 62.0;
static double s_charge_rate = 4.0;    /* %/s */
static double s_discharge_rate = 1.5; /* %/s */
static uint16_t s_pwm[LED_COUNT];
static uint32_t s_rng = 0x12345678u;

static uint32_t platform_ms(void)
{
#ifdef _WIN32
    return (uint32_t)GetTickCount();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
#endif
}

static int32_t noise_mv(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (int32_t)(s_rng % 7u) - 3; /* -3..+3 mV */
}

uint32_t hal_millis(void)
{
    return platform_ms();
}

bool hal_battery_read_mv(uint16_t *mv)
{
    if (mv == NULL) {
        return false;
    }

    int pct = (int)(s_soc + 0.5);
    if (pct < 0) {
        pct = 0;
    }
    if (pct > 100) {
        pct = 100;
    }

    int32_t value = battery_ocv_mv((uint8_t)pct);
    value += noise_mv();

    if (value < 2500) {
        value = 2500;
    }
    if (value > 4500) {
        value = 4500;
    }
    *mv = (uint16_t)value;
    return true;
}

bool hal_charger_present(void)
{
    return s_charger;
}

bool hal_power_key_down(void)
{
    return s_key_down;
}

void hal_led_set_pwm(uint8_t ch, uint16_t duty)
{
    if (ch >= LED_COUNT) {
        return;
    }
    if (duty > LED_PWM_MAX) {
        duty = LED_PWM_MAX;
    }
    s_pwm[ch] = duty;
}

void hal_log(const char *msg)
{
    if (msg != NULL) {
        fprintf(stderr, "[hal] %s\n", msg);
    }
}

void hal_sim_init(void)
{
    memset(s_pwm, 0, sizeof(s_pwm));
    s_initialized = true;
    s_charger = false;
    s_load = false;
    s_key_down = false;
    s_key_release_pending = false;
    s_key_release_at_ms = 0;
    s_last_update_ms = platform_ms();
    s_soc = 62.0;
    s_charge_rate = 4.0;
    s_discharge_rate = 1.5;
    s_rng = 0x12345678u;
}

void hal_sim_update(uint32_t now_ms)
{
    if (!s_initialized) {
        hal_sim_init();
        return;
    }

    /* 按键到点自动松开 */
    if (s_key_release_pending &&
        (int32_t)(now_ms - s_key_release_at_ms) >= 0) {
        s_key_down = false;
        s_key_release_pending = false;
    }

    uint32_t delta = now_ms - s_last_update_ms;
    s_last_update_ms = now_ms;
    if (delta > 250u) {
        delta = 250u; /* 调试暂停/窗口拖动后不要一次跳太多 */
    }
    double dt = (double)delta / 1000.0;

    if (s_charger) {
        s_soc += s_charge_rate * dt;
    }
    if (s_load) {
        s_soc -= s_discharge_rate * dt;
    }

    if (s_soc > 100.0) {
        s_soc = 100.0;
    }
    if (s_soc < 0.0) {
        s_soc = 0.0;
    }
}

void hal_sim_reset_clock(uint32_t now_ms)
{
    s_last_update_ms = now_ms;
}

void hal_sim_set_soc(int percent)
{
    if (percent < 0) {
        percent = 0;
    }
    if (percent > 100) {
        percent = 100;
    }
    s_soc = (double)percent;
}

int hal_sim_get_soc(void)
{
    return (int)(s_soc + 0.5);
}

void hal_sim_set_charger(bool plugged)
{
    s_charger = plugged;
}

void hal_sim_set_load(bool on)
{
    s_load = on;
}

void hal_sim_set_rates(double charge_pct_per_s, double discharge_pct_per_s)
{
    if (charge_pct_per_s > 0.0) {
        s_charge_rate = charge_pct_per_s;
    }
    if (discharge_pct_per_s > 0.0) {
        s_discharge_rate = discharge_pct_per_s;
    }
}

void hal_sim_key_set(bool down)
{
    s_key_down = down;
    s_key_release_pending = false;
}

void hal_sim_key_click(uint32_t hold_ms)
{
    if (hold_ms < 10u) {
        hold_ms = 10u;
    }
    s_key_down = true;
    s_key_release_pending = true;
    s_key_release_at_ms = platform_ms() + hold_ms;
}

void hal_sim_key_hold(uint32_t hold_ms)
{
    hal_sim_key_click(hold_ms);
}

void hal_sim_get_pwm(uint16_t out[LED_COUNT])
{
    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        out[i] = s_pwm[i];
    }
}
