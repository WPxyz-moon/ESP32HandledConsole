#include "game_input.h"

#include "esp_timer.h"

#include <string.h>

#define START_LONG_US   1000000LL
#define EXIT_COMBO_US   1500000LL

static uint32_t s_prev;
static uint32_t s_edges;
static int64_t s_press_us[BSP_KEY_COUNT];
static bool s_start_long;
static bool s_exit_combo;

void game_input_init(void)
{
    memset(s_press_us, 0, sizeof(s_press_us));
    s_prev = 0;
    s_edges = 0;
    s_start_long = false;
    s_exit_combo = false;
}

void game_input_update(void)
{
    uint32_t now_state = bsp_input_state();
    uint32_t pressed = now_state & ~s_prev;
    int64_t now = esp_timer_get_time();

    s_edges |= pressed;

    for (int i = 0; i < BSP_KEY_COUNT; ++i) {
        if (pressed & (1U << i)) {
            s_press_us[i] = now;
        }
    }

    bool start_held = (now_state & (1U << BSP_KEY_START)) != 0;
    bool b_held = (now_state & (1U << BSP_KEY_B)) != 0;

    if (start_held && b_held &&
        (now - s_press_us[BSP_KEY_START]) >= EXIT_COMBO_US &&
        (now - s_press_us[BSP_KEY_B]) >= EXIT_COMBO_US) {
        s_exit_combo = true;
    }

    /* Holding B while pressing START is the exit combo, not pause. */
    if (start_held && !b_held &&
        (now - s_press_us[BSP_KEY_START]) >= START_LONG_US) {
        s_start_long = true;
    }

    s_prev = now_state;
}

bool game_input_held(bsp_key_id_t id)
{
    if (id >= BSP_KEY_COUNT) {
        return false;
    }
    return (bsp_input_state() & (1U << id)) != 0;
}

bool game_input_take_edge(bsp_key_id_t id)
{
    if (id >= BSP_KEY_COUNT) {
        return false;
    }
    uint32_t bit = 1U << id;
    if ((s_edges & bit) == 0) {
        return false;
    }
    s_edges &= ~bit;
    return true;
}

uint8_t game_input_nes_buttons(void)
{
    uint32_t state = bsp_input_state();
    uint8_t out = 0;

    if (state & (1U << BSP_KEY_A)) {
        out |= NES_BTN_A;
    }
    if (state & (1U << BSP_KEY_B)) {
        out |= NES_BTN_B;
    }
    if (state & (1U << BSP_KEY_START)) {
        out |= NES_BTN_START;
    }
    if (state & (1U << BSP_KEY_CTRL)) {
        out |= NES_BTN_SELECT;
    }
    if (state & (1U << BSP_KEY_UP)) {
        out |= NES_BTN_UP;
    }
    if (state & (1U << BSP_KEY_DOWN)) {
        out |= NES_BTN_DOWN;
    }
    if (state & (1U << BSP_KEY_LEFT)) {
        out |= NES_BTN_LEFT;
    }
    if (state & (1U << BSP_KEY_RIGHT)) {
        out |= NES_BTN_RIGHT;
    }

    return out;
}

bool game_input_take_start_long(void)
{
    bool value = s_start_long;
    s_start_long = false;
    return value;
}

bool game_input_take_exit_combo(void)
{
    bool value = s_exit_combo;
    s_exit_combo = false;
    return value;
}
