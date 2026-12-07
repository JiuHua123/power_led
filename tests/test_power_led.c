/**
 * @file test_power_led.c
 * @brief 不接硬件的逻辑自测：用一个可编程的假 HAL 驱动状态机、电池和灯效。
 *
 * 覆盖：
 *   - 电压<->电量查表
 *   - 充电 1..5 颗逐级点亮、满电常亮
 *   - 放电 5 通道 0..500 亮度条
 *   - <20% 时 PWM125 + 1Hz 闪烁
 *   - 待机呼吸
 *   - 关机单击看电量 3s
 *   - 长按开关机、单击/长按死区
 *   - 空闲进待机、单击唤醒
 *   - 边充边放时充电优先
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "app_fsm.h"
#include "battery.h"
#include "hal.h"
#include "led.h"

/* ---------------- 假 HAL ---------------- */

static uint32_t g_now;
static bool g_key_down;
static bool g_charger;
static uint16_t g_battery_mv = 3870;
static uint16_t g_pwm[LED_COUNT];

uint32_t hal_millis(void)
{
    return g_now;
}

bool hal_battery_read_mv(uint16_t *mv)
{
    *mv = g_battery_mv;
    return true;
}

bool hal_charger_present(void)
{
    return g_charger;
}

bool hal_power_key_down(void)
{
    return g_key_down;
}

void hal_led_set_pwm(uint8_t ch, uint16_t duty)
{
    if (ch < LED_COUNT) {
        g_pwm[ch] = duty;
    }
}

void hal_log(const char *msg)
{
    (void)msg;
}

/* ---------------- 测试辅助 ---------------- */

static int g_failures;

static void check(bool cond, const char *name)
{
    if (cond) {
        printf("  [PASS] %s\n", name);
    } else {
        printf("  [FAIL] %s\n", name);
        ++g_failures;
    }
}

static void check_u16(uint16_t actual, uint16_t expected, const char *name)
{
    if (actual == expected) {
        printf("  [PASS] %s (=%u)\n", name, (unsigned)actual);
    } else {
        printf("  [FAIL] %s: 期望 %u，实际 %u\n", name, (unsigned)expected,
               (unsigned)actual);
        ++g_failures;
    }
}

static void get_pwm(uint16_t out[LED_COUNT])
{
    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        out[i] = g_pwm[i];
    }
}

static bool pwm_all_zero(void)
{
    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        if (g_pwm[i] != 0) {
            return false;
        }
    }
    return true;
}

static bool pwm_all_equal(void)
{
    for (uint8_t i = 1; i < LED_COUNT; ++i) {
        if (g_pwm[i] != g_pwm[0]) {
            return false;
        }
    }
    return true;
}

static void reset_all(uint16_t mv, bool charger)
{
    g_now = 0;
    g_key_down = false;
    g_charger = charger;
    g_battery_mv = mv;
    memset(g_pwm, 0, sizeof(g_pwm));

    battery_reset();
    led_init();
    app_init(0);
}

static void settle_battery(uint16_t mv)
{
    g_battery_mv = mv;
    for (int i = 0; i < 10; ++i) {
        g_now += 100;
        battery_update(g_now);
    }
}

/* ---------------- 用例 ---------------- */

static void test_battery_mapping(void)
{
    printf("\n[电池曲线]\n");
    check_u16(battery_mv_to_percent(4200), 100, "4.20V -> 100%");
    check_u16(battery_mv_to_percent(3300), 0, "3.30V -> 0%");
    check(battery_mv_to_percent(3765) >= 29 &&
              battery_mv_to_percent(3765) <= 31,
          "3.765V -> 约 30%");
    check_u16(battery_ocv_mv(50), 3870, "50% -> 3.87V");
    check_u16(battery_ocv_mv(0), 3300, "0% -> 3.30V");
}

static void test_charge_progress(void)
{
    printf("\n[充电模板：逐级点亮]\n");
    uint16_t pwm[LED_COUNT];

    led_init();
    led_update(LED_MODE_CHARGE, 0, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 0, "0% 时至少亮 LED1，提示正在充电");

    led_update(LED_MODE_CHARGE, 20, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 0, "20% 亮 1 颗");

    led_update(LED_MODE_CHARGE, 21, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 0, "21% 亮 2 颗");

    led_update(LED_MODE_CHARGE, 61, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 500 &&
              pwm[3] == 500 && pwm[4] == 0,
          "61% 亮 4 颗");

    led_update(LED_MODE_CHARGE, 100, true, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 500 &&
              pwm[3] == 500 && pwm[4] == 500,
          "满电 5 颗常亮");
}

static void test_discharge_bar(void)
{
    printf("\n[放电模板：5 通道 PWM 亮度条]\n");
    uint16_t pwm[LED_COUNT];

    led_init();
    led_update(LED_MODE_DISCHARGE, 100, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 500 &&
              pwm[3] == 500 && pwm[4] == 500,
          "100% -> 5 颗 500");

    led_update(LED_MODE_DISCHARGE, 50, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 250 &&
              pwm[3] == 0 && pwm[4] == 0,
          "50% -> 2 颗全亮 + 1 颗半亮");

    led_update(LED_MODE_DISCHARGE, 0, false, 0);
    get_pwm(pwm);
    check(pwm_all_zero(), "0% -> 全灭");
}

static void test_low_battery_blink(void)
{
    printf("\n[低电量：PWM125 闪烁]\n");
    uint16_t pwm[LED_COUNT];

    led_init();
    led_update(LED_MODE_DISCHARGE, 15, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 125 && pwm[1] == 0, "15% 亮相位：LED1 压到 125");

    led_update(LED_MODE_DISCHARGE, 15, false, 500);
    get_pwm(pwm);
    check(pwm_all_zero(), "15% 灭相位：全灭");

    led_update(LED_MODE_DISCHARGE, 15, false, 1000);
    get_pwm(pwm);
    check(pwm[0] == 125, "15% 1s 后重新亮起");

    led_update(LED_MODE_DISCHARGE, 5, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 125, "5% 时也保持 125 的警告亮度");

    led_update(LED_MODE_DISCHARGE, 20, false, 500);
    get_pwm(pwm);
    check(pwm[0] == 500, "正好 20% 不闪烁、正常亮度");

    /* 关机看电量是“稳定读数”，低电量也不闪。 */
    led_update(LED_MODE_GAUGE, 15, false, 0);
    get_pwm(pwm);
    uint16_t first = pwm[0];
    led_update(LED_MODE_GAUGE, 15, false, 500);
    get_pwm(pwm);
    check(first == 375 && pwm[0] == first, "看电量模式低电量不闪、稳定 375");
}

static void test_breath(void)
{
    printf("\n[待机呼吸]\n");
    uint16_t pwm[LED_COUNT];

    led_init();
    led_update(LED_MODE_BREATH, 50, false, 0);
    get_pwm(pwm);
    check(pwm[0] == 0 && pwm_all_equal(), "相位 0：全灭");

    led_update(LED_MODE_BREATH, 50, false, 750);
    get_pwm(pwm);
    check(pwm_all_equal() && pwm[0] >= 240 && pwm[0] <= 260,
          "相位 1/4：约 250");

    led_update(LED_MODE_BREATH, 50, false, 1500);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm_all_equal(), "相位 1/2：全亮 500");
}

static void test_battery_filter_and_full(void)
{
    printf("\n[电池滤波与满电判断]\n");
    const battery_status_t *b;

    g_now = 0;
    g_charger = false;
    g_battery_mv = 4200;
    battery_init(0);
    b = battery_get();
    check_u16(b->percent, 100, "初始 4.20V -> 100%");

    settle_battery(3300);
    b = battery_get();
    check_u16(b->percent, 0, "连续 3.30V -> 0%");

    g_charger = true;
    settle_battery(4260);
    b = battery_get();
    check(b->full, "4.26V + 插电 -> full");
    check(!b->charging, "满电时 charging=false");
    check_u16(b->percent, 100, "满电 100%");
}

static void test_short_click_gauge(void)
{
    printf("\n[关机单击看电量]\n");
    reset_all(3870, false); /* 50% */

    g_key_down = true;
    app_tick(1000);
    g_key_down = false;
    app_tick(1200); /* 按住 200ms 后松开 */

    check(app_state() == APP_STATE_GAUGE, "200ms 单击 -> 看电量");
    check(app_display_mode() == LED_MODE_GAUGE, "灯效为 GAUGE");
    check(!pwm_all_zero(), "电量条亮起");

    app_tick(4199);
    check(app_state() == APP_STATE_GAUGE, "3 秒内保持显示");
    app_tick(4200);
    check(app_state() == APP_STATE_OFF, "3 秒后自动回关机");
    check(pwm_all_zero(), "回关机后灯全灭");
}

static void test_dead_zone(void)
{
    printf("\n[单击/长按死区]\n");
    reset_all(3870, false);

    g_key_down = true;
    app_tick(5000);
    g_key_down = false;
    app_tick(6000); /* 按了 1s：超过单击上限，又没到长按 */

    check(app_state() == APP_STATE_OFF, "按 1s 不触发单击，也不开机");
}

static void test_long_press_power(void)
{
    printf("\n[长按开关机]\n");
    reset_all(3870, false);

    g_key_down = true;
    app_tick(1000);
    app_tick(2500); /* 按住 1.5s */
    check(app_state() == APP_STATE_ON, "长按 1.5s -> 开机");

    g_key_down = false;
    app_tick(2600);
    check(app_state() == APP_STATE_ON, "松手不会误触发单击");

    g_key_down = true;
    app_tick(3000);
    app_tick(4500);
    check(app_state() == APP_STATE_OFF, "再长按 1.5s -> 关机");
}

static void test_standby_and_wake(void)
{
    printf("\n[空闲待机 + 单击唤醒]\n");
    reset_all(3870, false);

    app_config_t cfg = {
        .idle_timeout_ms = 2000,
        .gauge_ms = 3000,
        .short_click_max_ms = 700,
        .long_press_ms = 1500,
    };
    app_set_config(&cfg);
    app_init(0);

    g_key_down = true;
    app_tick(500);
    app_tick(2000); /* 长按到 1.5s，开机，活动时间重置为 2000 */
    g_key_down = false;
    app_tick(2100);

    app_tick(3999);
    check(app_state() == APP_STATE_ON, "空闲未满 2s 仍在开机");
    app_tick(4000);
    check(app_state() == APP_STATE_STANDBY, "空闲 2s -> 待机");
    check(app_display_mode() == LED_MODE_BREATH, "待机灯效为呼吸");
    check(pwm_all_equal(), "5 颗灯同步呼吸");

    g_key_down = true;
    app_tick(4500);
    g_key_down = false;
    app_tick(4700);
    check(app_state() == APP_STATE_ON, "待机单击 -> 唤醒开机");
    check(app_display_mode() == LED_MODE_DISCHARGE, "唤醒后回到放电灯效");
}

static void test_charge_priority(void)
{
    printf("\n[边充边放：充电优先]\n");
    reset_all(4000, true); /* 插着电，约 70% */
    app_init(0);

    check(app_state() == APP_STATE_OFF, "关机但插着电");
    check(app_display_mode() == LED_MODE_CHARGE, "关机插电也显示充电指示");
    uint16_t pwm[LED_COUNT];
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[3] == 500 && pwm[4] == 0,
          "关机充电按 70% 亮 4 颗");

    g_key_down = true;
    app_tick(100);
    app_tick(1600); /* 长按开机，同时仍插着电 */
    g_key_down = false;
    app_tick(1700);

    check(app_state() == APP_STATE_ON, "已开机");
    check(app_display_mode() == LED_MODE_CHARGE, "插着电时灯效仍是充电指示");

    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 500 &&
              pwm[3] == 500 && pwm[4] == 0,
          "按 70% 逐级点亮 4 颗，而不是放电亮度条");

    g_charger = false;
    app_tick(1800);
    check(app_display_mode() == LED_MODE_DISCHARGE, "拔掉充电器 -> 恢复放电灯效");
}

static void test_charger_full_steady(void)
{
    printf("\n[充满常亮]\n");
    reset_all(4260, true);
    app_init(0);

    check(battery_get()->full, "4.26V 插电判定为满电");
    check(app_display_mode() == LED_MODE_CHARGE, "充电灯效");

    app_tick(0);
    uint16_t pwm[LED_COUNT];
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[1] == 500 && pwm[2] == 500 &&
              pwm[3] == 500 && pwm[4] == 500,
          "5 颗全亮");

    app_tick(1500);
    get_pwm(pwm);
    check(pwm[0] == 500 && pwm[4] == 500, "不会闪烁，持续常亮");
}

int main(void)
{
    printf("Power LED 逻辑自测\n");
    printf("==================\n");

    test_battery_mapping();
    test_battery_filter_and_full();
    test_charge_progress();
    test_discharge_bar();
    test_low_battery_blink();
    test_breath();
    test_short_click_gauge();
    test_dead_zone();
    test_long_press_power();
    test_standby_and_wake();
    test_charge_priority();
    test_charger_full_steady();

    printf("\n==================\n");
    if (g_failures == 0) {
        printf("全部通过\n");
        return 0;
    }
    printf("失败 %d 项\n", g_failures);
    return 1;
}
