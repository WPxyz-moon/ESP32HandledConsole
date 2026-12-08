#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Programmatic star-burst pet (docs/09 §6 / §10.2).
 *
 * Drawn with LVGL draw primitives in the object's draw callback, so it costs
 * zero image bytes. A single lv_timer drives blinking, mouth animation,
 * thinking rotation and dizzy wobble.
 *
 * The app layer owns the state machine; this module only renders an
 * expression. ai_pet_set_expr() is safe to call from any LVGL context.
 */

typedef enum {
    AI_PET_IDLE = 0,   /* soft breathing + blink                */
    AI_PET_LISTENING,  /* ears up, big eyes, small open mouth   */
    AI_PET_THINKING,   /* slow spin, dot eyes, flat mouth       */
    AI_PET_SPEAKING,   /* mouth opens/closes                    */
    AI_PET_HAPPY,      /* ^ ^ eyes, big smile                   */
    AI_PET_DIZZY,      /* x x eyes, wobble, round mouth         */
    AI_PET_SLEEP,      /* closed eyes, Zzz                       */
    AI_PET_ERROR,      /* slanted eyes, frown, grey             */
    AI_PET_EXPR_COUNT
} ai_pet_expr_t;

/* Create the pet as a child of parent, centered at (cx, cy) with radius r.
 * Must be called from the LVGL task context. */
esp_err_t ai_pet_init(lv_obj_t *parent, lv_coord_t cx, lv_coord_t cy,
                      lv_coord_t radius);

void ai_pet_set_expr(ai_pet_expr_t expr);
ai_pet_expr_t ai_pet_expr(void);

/* Repaint the pet (e.g. after the theme/accent color changed). */
void ai_pet_refresh(void);

#ifdef __cplusplus
}
#endif