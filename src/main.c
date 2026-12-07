/**
 * @file main.c
 * @brief PC 模拟器入口：把虚拟硬件、状态机、LED 效果和终端界面接起来。
 *
 * 运行后是一个实时界面，按键控制“虚拟硬件”：
 *   space  电源键单击 200ms（关机时查看电量，开机时刷新空闲计时）
 *   h      电源键长按 2500ms（开机 / 关机）
 *   c      插拔充电器
 *   [ ]    电量 -5% / +5%
 *   s      强制进入待机（省得等 30 秒）
 *   q      退出
 */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_fsm.h"
#include "battery.h"
#include "hal_sim.h"
#include "led.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <conio.h>
#else
#include <termios.h>
#include <time.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#endif

#define UI_LOG_LINES 5
#define UI_LOG_LEN 96

static char s_logs[UI_LOG_LINES][UI_LOG_LEN];
static int s_log_count;

#ifdef _WIN32
static void platform_init(void)
{
    SetConsoleOutputCP(CP_UTF8);
    HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(handle, &mode)) {
        mode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(handle, mode);
    }
    printf("\x1b[2J\x1b[?25l");
}

static void platform_restore(void)
{
    printf("\x1b[?25h\n");
    fflush(stdout);
}

static int platform_getch(void)
{
    if (_kbhit()) {
        return _getch();
    }
    return -1;
}

static void sleep_ms(int ms)
{
    Sleep((DWORD)ms);
}
#else
static struct termios s_old_termios;
static bool s_termios_saved;

static void platform_init(void)
{
    if (isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &s_old_termios) == 0) {
        struct termios raw = s_old_termios;
        raw.c_lflag &= (tcflag_t) ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        s_termios_saved = true;
    }
    printf("\x1b[2J\x1b[?25l");
}

static void platform_restore(void)
{
    if (s_termios_saved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &s_old_termios);
    }
    printf("\x1b[?25h\n");
    fflush(stdout);
}

static int platform_getch(void)
{
    unsigned char c;
    if (read(STDIN_FILENO, &c, 1) == 1) {
        return (int)c;
    }
    return -1;
}

static void sleep_ms(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}
#endif

static void ui_log(const char *fmt, ...)
{
    char text[UI_LOG_LEN];
    va_list args;
    va_start(args, fmt);
    vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);

    if (s_log_count < UI_LOG_LINES) {
        snprintf(s_logs[s_log_count], UI_LOG_LEN, "%s", text);
        ++s_log_count;
    } else {
        for (int i = 1; i < UI_LOG_LINES; ++i) {
            memcpy(s_logs[i - 1], s_logs[i], UI_LOG_LEN);
        }
        snprintf(s_logs[UI_LOG_LINES - 1], UI_LOG_LEN, "%s", text);
    }
}

static void make_bar(char *buf, size_t size, uint16_t value, uint16_t max_value,
                     uint8_t cells)
{
    if (size == 0) {
        return;
    }
    int filled = (int)((uint32_t)value * cells / max_value);
    if (filled > cells) {
        filled = cells;
    }
    if (filled < 0) {
        filled = 0;
    }
    int pos = 0;
    for (int i = 0; i < cells && pos < (int)size - 1; ++i) {
        buf[pos++] = (i < filled) ? '#' : '.';
    }
    buf[pos] = '\0';
}

static const char *charge_text(const battery_status_t *b)
{
    if (b->full) {
        return "已充满";
    }
    if (b->charging) {
        return "充电中";
    }
    if (b->charger_present) {
        return "已插电";
    }
    return "放电中";
}

static void render(void)
{
    const battery_status_t *b = battery_get();
    app_state_t state = app_state();
    led_mode_t mode = app_display_mode();
    uint16_t pwm[LED_COUNT];
    led_get_channels(pwm);

    char battery_bar[24];
    char led_bar[24];

    make_bar(battery_bar, sizeof(battery_bar), b->percent, 100, 20);

    printf("\x1b[H");
    printf("============================================================\x1b[K\n");
    printf("  5-LED 电源指示灯模拟器 (PC)\x1b[K\n");
    printf("  [q]退出 [c]充电器 [space]单击 [h]长按 [s]待机 [/]电量\x1b[K\n");
    printf("------------------------------------------------------------\x1b[K\n");
    printf("  系统状态 : %s        灯效 : %s\x1b[K\n", app_state_name(state),
           led_mode_name(mode));
    printf("  电池     : %3u%%  %4u mV   %s\x1b[K\n", b->percent, b->voltage_mv,
           charge_text(b));
    printf("  充电器   : %s        电源键 : %s\x1b[K\n",
           b->charger_present ? "已插入" : "未插入",
           hal_power_key_down() ? "按下" : "松开");
    printf("  电量条   : [%s] %u%%\x1b[K\n", battery_bar, b->percent);
    printf("------------------------------------------------------------\x1b[K\n");

    for (uint8_t i = 0; i < LED_COUNT; ++i) {
        make_bar(led_bar, sizeof(led_bar), pwm[i], LED_PWM_MAX, 20);
        printf("  LED%u [%s] %3u\x1b[K\n", (unsigned)(i + 1u), led_bar, pwm[i]);
    }

    printf("------------------------------------------------------------\x1b[K\n");
    printf("  最近事件:\x1b[K\n");
    for (int i = 0; i < s_log_count; ++i) {
        printf("   > %s\x1b[K\n", s_logs[i]);
    }
    printf("============================================================\x1b[K\n");
    printf("\x1b[J");
    fflush(stdout);
}

static bool handle_input(void)
{
    int c = platform_getch();
    if (c < 0) {
        return true;
    }

    switch (c) {
    case 'q':
    case 'Q':
        return false;

    case ' ':
        hal_sim_key_click(200u);
        ui_log("电源键单击 200ms（松开后判定）");
        break;

    case 'h':
    case 'H':
        hal_sim_key_hold(2500u);
        ui_log("电源键长按 2500ms（1.5s 时触发）");
        break;

    case 'c':
    case 'C': {
        bool plugged = !hal_charger_present();
        hal_sim_set_charger(plugged);
        break;
    }

    case '[': {
        int soc = hal_sim_get_soc() - 5;
        if (soc < 0) {
            soc = 0;
        }
        hal_sim_set_soc(soc);
        ui_log("电量手动设为 %d%%", soc);
        break;
    }

    case ']': {
        int soc = hal_sim_get_soc() + 5;
        if (soc > 100) {
            soc = 100;
        }
        hal_sim_set_soc(soc);
        ui_log("电量手动设为 %d%%", soc);
        break;
    }

    case 's':
    case 'S':
        app_sim_enter_standby(hal_millis());
        break;

    default:
        break;
    }
    return true;
}

static void log_transitions(app_state_t *prev_state, led_mode_t *prev_mode,
                            bool *prev_charger, bool *prev_full,
                            uint8_t *prev_percent)
{
    const battery_status_t *b = battery_get();

    if (app_state() != *prev_state) {
        ui_log("状态变化: %s -> %s", app_state_name(*prev_state),
               app_state_name(app_state()));
        *prev_state = app_state();
    }
    if (app_display_mode() != *prev_mode) {
        ui_log("灯效切换: %s", led_mode_name(app_display_mode()));
        *prev_mode = app_display_mode();
    }
    if (b->charger_present != *prev_charger) {
        ui_log(b->charger_present ? "充电器插入" : "充电器拔出");
        *prev_charger = b->charger_present;
    }
    if (b->full && !*prev_full) {
        ui_log("电池已充满，5 颗灯常亮");
    }
    if (b->percent < 20u && *prev_percent >= 20u) {
        ui_log("电量低于 20%%，低电量闪烁");
    }
    *prev_full = b->full;
    *prev_percent = b->percent;
}

static void demo_report(uint32_t now_ms, const char *event)
{
    const battery_status_t *b = battery_get();
    uint16_t pwm[LED_COUNT];
    led_get_channels(pwm);

    printf("[%6.2fs] %-20s | %s | %s | %3u%% | %4umV | LED %u/%u/%u/%u/%u\n",
           (double)now_ms / 1000.0, event, app_state_name(app_state()),
           led_mode_name(app_display_mode()), b->percent, b->voltage_mv,
           (unsigned)pwm[0], (unsigned)pwm[1], (unsigned)pwm[2],
           (unsigned)pwm[3], (unsigned)pwm[4]);
}

typedef enum {
    DEMO_KEY_DOWN = 0,
    DEMO_KEY_UP,
    DEMO_CHARGER_ON,
    DEMO_CHARGER_OFF,
    DEMO_SOC
} demo_action_kind_t;

typedef struct {
    uint32_t at_ms;
    demo_action_kind_t kind;
    int value;
} demo_action_t;

/* 一段 24 秒的自动演示，覆盖规格书里的每一条灯效。 */
static const demo_action_t kDemoActions[] = {
    {1000, DEMO_KEY_DOWN, 0},
    {1200, DEMO_KEY_UP, 0},     /* 200ms 单击 -> 关机看电量 */
    {4000, DEMO_KEY_DOWN, 0},
    {5600, DEMO_KEY_UP, 0},     /* 1.6s 长按 -> 开机 */
    {8000, DEMO_CHARGER_ON, 0}, /* 边充边放 -> 充电优先 */
    {9000, DEMO_SOC, 45},
    {11000, DEMO_SOC, 100},     /* 跳满电 -> 5 颗常亮 */
    {13000, DEMO_CHARGER_OFF, 0}, /* 待机 + 拔电 -> 呼吸 */
    {14000, DEMO_KEY_DOWN, 0},
    {14200, DEMO_KEY_UP, 0},    /* 单击唤醒 */
    {16000, DEMO_SOC, 19},      /* 低于 20% -> PWM125 闪烁 */
    {18000, DEMO_KEY_DOWN, 0},
    {19600, DEMO_KEY_UP, 0},    /* 长按关机 */
    {20000, DEMO_KEY_DOWN, 0},
    {20200, DEMO_KEY_UP, 0},    /* 关机单击看电量 */
};
#define DEMO_ACTION_COUNT \
    ((int)(sizeof(kDemoActions) / sizeof(kDemoActions[0])))
#define DEMO_END_MS 24000u

static void run_demo(void)
{
    printf("=== 自动演示（虚拟时间，每帧 20ms）===\n");
    printf("时间     事件                 | 状态 | 灯效 | 电量 | 电压 | LED1..5\n");
    printf("--------------------------------------------------------------------\n");

    hal_sim_init();
    hal_sim_reset_clock(0);
    hal_sim_set_soc(18);
    app_init(0);

    app_config_t cfg = {
        .idle_timeout_ms = 6000u,
        .gauge_ms = 3000u,
        .short_click_max_ms = 700u,
        .long_press_ms = 1500u,
    };
    app_set_config(&cfg);

    demo_report(0, "初始状态");

    app_state_t prev_state = app_state();
    led_mode_t prev_mode = app_display_mode();
    bool prev_full = battery_get()->full;
    bool prev_charger = battery_get()->charger_present;
    int action_index = 0;
    uint32_t pending_report_ms = 0;

    for (uint32_t now = 0; now <= DEMO_END_MS; now += 20u) {
        const char *event = NULL;
        char event_buf[64];

        while (action_index < DEMO_ACTION_COUNT &&
               kDemoActions[action_index].at_ms <= now) {
            const demo_action_t *a = &kDemoActions[action_index];
            switch (a->kind) {
            case DEMO_KEY_DOWN:
                hal_sim_key_set(true);
                event = "按下电源键";
                break;
            case DEMO_KEY_UP:
                hal_sim_key_set(false);
                event = "松开电源键";
                break;
            case DEMO_CHARGER_ON:
                hal_sim_set_charger(true);
                event = "插入充电器";
                break;
            case DEMO_CHARGER_OFF:
                hal_sim_set_charger(false);
                event = "拔出充电器";
                break;
            case DEMO_SOC:
                hal_sim_set_soc(a->value);
                snprintf(event_buf, sizeof(event_buf), "设置电量 %d%%", a->value);
                event = event_buf;
                pending_report_ms = now + 1000u; /* 等滤波稳定再报一次 */
                break;
            default:
                break;
            }
            ++action_index;
        }

        hal_sim_update(now);
        app_tick(now);
        hal_sim_set_load(app_state() == APP_STATE_ON ||
                         app_state() == APP_STATE_STANDBY);

        bool state_changed = (app_state() != prev_state) ||
                             (app_display_mode() != prev_mode);
        bool full_changed = (battery_get()->full != prev_full);
        bool charger_changed =
            (battery_get()->charger_present != prev_charger);

        if (event != NULL || state_changed || full_changed || charger_changed) {
            demo_report(now, event != NULL ? event : "状态迁移");
        }
        if (pending_report_ms != 0 &&
            (int32_t)(now - pending_report_ms) >= 0) {
            demo_report(now, "电量稳定后");
            pending_report_ms = 0;
        }

        prev_state = app_state();
        prev_mode = app_display_mode();
        prev_full = battery_get()->full;
        prev_charger = battery_get()->charger_present;
    }

    printf("\n演示结束：关机、看电量、开机放电、低电量闪烁、待机呼吸、\n");
    printf("充电逐级点亮、满电常亮、边充边放优先，全部走了一遍。\n");
}

static void usage(const char *program)
{
    printf("用法: %s [选项]\n", program);
    printf("  --soc N             初始电量 0..100（默认 62）\n");
    printf("  --charger           启动时插着充电器\n");
    printf("  --idle-ms N         开机空闲多久进待机（默认 30000）\n");
    printf("  --gauge-ms N        关机看电量持续多久（默认 3000）\n");
    printf("  --charge-rate F     充电速度 %%每秒（默认 4.0）\n");
    printf("  --discharge-rate F  放电速度 %%每秒（默认 1.5）\n");
    printf("  --demo              自动演示一遍所有灯效后退出\n");
    printf("  --help              显示本帮助\n");
}

int main(int argc, char **argv)
{
    int start_soc = 62;
    bool start_charger = false;
    bool demo_mode = false;
    double charge_rate = 4.0;
    double discharge_rate = 1.5;
    app_config_t cfg = {
        .idle_timeout_ms = 30000u,
        .gauge_ms = 3000u,
        .short_click_max_ms = 700u,
        .long_press_ms = 1500u,
    };

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--soc") == 0 && i + 1 < argc) {
            start_soc = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--charger") == 0) {
            start_charger = true;
        } else if (strcmp(argv[i], "--idle-ms") == 0 && i + 1 < argc) {
            cfg.idle_timeout_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--gauge-ms") == 0 && i + 1 < argc) {
            cfg.gauge_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--charge-rate") == 0 && i + 1 < argc) {
            charge_rate = atof(argv[++i]);
        } else if (strcmp(argv[i], "--discharge-rate") == 0 && i + 1 < argc) {
            discharge_rate = atof(argv[++i]);
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_mode = true;
        } else if (strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "未知参数: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    if (start_soc < 0) {
        start_soc = 0;
    }
    if (start_soc > 100) {
        start_soc = 100;
    }

    atexit(platform_restore);
    platform_init();

    if (demo_mode) {
        run_demo();
        return 0;
    }

    hal_sim_init();
    hal_sim_set_soc(start_soc);
    hal_sim_set_charger(start_charger);
    hal_sim_set_rates(charge_rate, discharge_rate);

    app_init(hal_millis());
    app_set_config(&cfg);

    ui_log("模拟器启动，初始电量 %d%%", start_soc);
    if (start_charger) {
        ui_log("充电器已插入");
    }

    app_state_t prev_state = app_state();
    led_mode_t prev_mode = app_display_mode();
    bool prev_charger = battery_get()->charger_present;
    bool prev_full = battery_get()->full;
    uint8_t prev_percent = battery_get()->percent;

    bool running = true;
    while (running) {
        uint32_t now = hal_millis();
        hal_sim_update(now);

        running = handle_input();
        if (!running) {
            break;
        }

        app_tick(now);
        hal_sim_set_load(app_state() == APP_STATE_ON ||
                         app_state() == APP_STATE_STANDBY);

        log_transitions(&prev_state, &prev_mode, &prev_charger, &prev_full,
                        &prev_percent);
        render();
        sleep_ms(20);
    }

    return 0;
}
