/**
 * @file app_fsm.c
 * @brief 整机业务状态机实现。
 *
 */
#include "app_fsm.h"

#include "battery.h"
#include "hal.h"

#define KEY_DEBOUNCE_MS 30u

static app_config_t s_cfg = {
    .idle_timeout_ms = 30000u,
    .gauge_ms = 3000u,
    .short_click_max_ms = 700u,
    .long_press_ms = 1500u,
};

static app_state_t s_state;
static led_mode_t s_display;
static bool s_key_prev;
static bool s_long_fired;
static uint32_t s_press_start_ms;
static uint32_t s_last_activity_ms;
static uint32_t s_gauge_deadline_ms;

static void short_click_action(uint32_t now_ms)
{
    s_last_activity_ms = now_ms;

    switch (s_state) {
    case APP_STATE_OFF:
        /* 关机单击：亮起电量条，3 秒后自动熄灭。 */
        s_state = APP_STATE_GAUGE;
        s_gauge_deadline_ms = now_ms + s_cfg.gauge_ms;
        break;

    case APP_STATE_GAUGE:
        /* 看电量期间再点一下，重新计时。 */
        s_gauge_deadline_ms = now_ms + s_cfg.gauge_ms;
        break;

    case APP_STATE_STANDBY:
        /* 待机单击：唤醒到开机放电。 */
        s_state = APP_STATE_ON;
        break;

    case APP_STATE_ON:
    default:
        /* 开机时单击只算一次“有操作”，用于推迟待机。 */
        break;
    }
}

static void long_press_action(uint32_t now_ms)
{
    s_last_activity_ms = now_ms;

    if (s_state == APP_STATE_OFF || s_state == APP_STATE_GAUGE) {
        s_state = APP_STATE_ON; /* 长按开机 */
    } else {
        s_state = APP_STATE_OFF; /* 开机/待机时长按关机 */
    }
}

static void handle_key(uint32_t now_ms)
{
    bool key = hal_power_key_down();

    if (key && !s_key_prev) {
        /* 按下沿 */
        s_press_start_ms = now_ms;
        s_long_fired = false;
        s_last_activity_ms = now_ms;
    }

    if (key && s_key_prev) {
        /* 按住期间：到 1.5s 立刻执行长按动作，不用等松手。 */
        uint32_t held = now_ms - s_press_start_ms;
        if (!s_long_fired && held >= s_cfg.long_press_ms) {
            s_long_fired = true;
            long_press_action(now_ms);
        }
    }

    if (!key && s_key_prev) {
        /* 松开沿：只有没触发长按、且时长在消抖与单击上限之间才算单击。 */
        uint32_t held = now_ms - s_press_start_ms;
        if (!s_long_fired && held >= KEY_DEBOUNCE_MS &&
            held <= s_cfg.short_click_max_ms) {
            short_click_action(now_ms);
        }
    }

    s_key_prev = key;
}

static void handle_timers(uint32_t now_ms)
{
    if (s_state == APP_STATE_GAUGE &&
        (int32_t)(now_ms - s_gauge_deadline_ms) >= 0) {
        s_state = APP_STATE_OFF;
    }

    if (s_state == APP_STATE_ON && !s_key_prev &&
        (uint32_t)(now_ms - s_last_activity_ms) >= s_cfg.idle_timeout_ms) {
        s_state = APP_STATE_STANDBY;
    }
}

static led_mode_t select_display_mode(void)
{
    const battery_status_t *b = battery_get();

    /* 充电优先：边充边放、关机充电，都走充电模板。 */
    if (b->charger_present) {
        return LED_MODE_CHARGE;
    }

    switch (s_state) {
    case APP_STATE_GAUGE:
        return LED_MODE_GAUGE;
    case APP_STATE_ON:
        return LED_MODE_DISCHARGE;
    case APP_STATE_STANDBY:
        return LED_MODE_BREATH;
    case APP_STATE_OFF:
    default:
        return LED_MODE_OFF;
    }
}

static void update_display(uint32_t now_ms)
{
    const battery_status_t *b = battery_get();

    s_display = select_display_mode();
    led_update(s_display, b->percent, b->full, now_ms);
}

void app_init(uint32_t now_ms)
{
    battery_init(now_ms);
    led_init();

    s_state = APP_STATE_OFF;
    s_display = LED_MODE_OFF;
    s_key_prev = false;
    s_long_fired = false;
    s_press_start_ms = now_ms;
    s_last_activity_ms = now_ms;
    s_gauge_deadline_ms = now_ms;

    update_display(now_ms);
}

void app_set_config(const app_config_t *cfg)
{
    if (cfg == NULL) {
        return;
    }

    s_cfg = *cfg;
    if (s_cfg.idle_timeout_ms < 1000u) {
        s_cfg.idle_timeout_ms = 1000u;
    }
    if (s_cfg.gauge_ms < 500u) {
        s_cfg.gauge_ms = 500u;
    }
    if (s_cfg.long_press_ms < 500u) {
        s_cfg.long_press_ms = 500u;
    }
    if (s_cfg.short_click_max_ms < s_cfg.long_press_ms / 2u) {
        s_cfg.short_click_max_ms = s_cfg.long_press_ms / 2u;
    }
    if (s_cfg.short_click_max_ms >= s_cfg.long_press_ms) {
        s_cfg.short_click_max_ms = s_cfg.long_press_ms - 1u;
    }
}

void app_tick(uint32_t now_ms)
{
    battery_update(now_ms);
    handle_key(now_ms);
    handle_timers(now_ms);
    update_display(now_ms);
}

app_state_t app_state(void)
{
    return s_state;
}

led_mode_t app_display_mode(void)
{
    return s_display;
}

const char *app_state_name(app_state_t state)
{
    switch (state) {
    case APP_STATE_GAUGE:
        return "关机看电量";
    case APP_STATE_ON:
        return "开机放电";
    case APP_STATE_STANDBY:
        return "待机";
    case APP_STATE_OFF:
    default:
        return "关机";
    }
}

void app_sim_enter_standby(uint32_t now_ms)
{
    if (s_state == APP_STATE_ON) {
        s_state = APP_STATE_STANDBY;
        s_last_activity_ms = now_ms;
    }
}
