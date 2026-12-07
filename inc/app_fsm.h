/**
 * @file app_fsm.h
 * @brief 整机业务状态机：关机 / 关机看电量 / 开机放电 / 待机。
 *
 * 它负责三件事：
 *   1. 电源键的短按/长按判定；
 *   2. 空闲自动进待机、看电量超时回关机；
 *   3. 根据“充电器是否插入、电量、当前状态”决定灯效模式，
 *      并保证“边充边放时充电指示优先”。
 */
#ifndef APP_FSM_H
#define APP_FSM_H

#include <stdbool.h>
#include <stdint.h>

#include "led.h"

typedef enum {
    APP_STATE_OFF = 0, /**< 关机：灯全灭（插着充电器时仍显示充电） */
    APP_STATE_GAUGE,   /**< 关机状态下单击看电量，持续几秒 */
    APP_STATE_ON,      /**< 开机：放电视模板 */
    APP_STATE_STANDBY  /**< 待机：呼吸灯 */
} app_state_t;

typedef struct {
    uint32_t idle_timeout_ms;   /**< 开机后多久无按键操作进待机，默认 30000 */
    uint32_t gauge_ms;          /**< 关机看电量持续多久，默认 3000 */
    uint32_t short_click_max_ms;/**< 按下时长 <= 此值算单击，默认 700 */
    uint32_t long_press_ms;     /**< 按住 >= 此值算长按，默认 1500 */
} app_config_t;

/** 初始化状态机、电池模块和 LED（应在硬件初始化完成后调用一次）。 */
void app_init(uint32_t now_ms);

/** 必须在 app_init() 之后、首次 app_tick() 之前调用。 */
void app_set_config(const app_config_t *cfg);

/** 主循环周期调用，建议 10..50ms。内部会推进电池采样和灯效。 */
void app_tick(uint32_t now_ms);

app_state_t app_state(void);

/** 当前实际灯效模式（已经处理了充电优先）。 */
led_mode_t app_display_mode(void);

const char *app_state_name(app_state_t state);

/**
 * 仅用于 PC 演示/测试：把“开机”直接推进到“待机”，
 * 省得为了看呼吸灯干等 30 秒。正常业务不会调用它。
 */
void app_sim_enter_standby(uint32_t now_ms);

#endif /* APP_FSM_H */
