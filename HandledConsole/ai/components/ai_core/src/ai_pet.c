#include "ai_pet.h"

#include "esp_log.h"

#define TAG "ai_pet"

#define PET_TICK_MS   60
#define PET_SPIKES    8
#define PET_POINTS    (PET_SPIKES * 2)

/* Animation phases, in ticks of PET_TICK_MS. */
#define BLINK_PERIOD  40   /* ~2.4 s */
#define BLINK_TICKS   2    /* ~120 ms */

static lv_obj_t *s_pet;
static lv_coord_t s_radius;
static ai_pet_expr_t s_expr = AI_PET_IDLE;
static uint16_t s_phase;
static lv_timer_t *s_timer;

static lv_color_t expr_color(ai_pet_expr_t e)
{
    switch (e) {
    case AI_PET_LISTENING: return lv_color_hex(0x4FC3F7);
    case AI_PET_THINKING:  return lv_color_hex(0x9B8CFF);
    case AI_PET_SPEAKING:  return lv_color_hex(0x3AA0FF);
    case AI_PET_HAPPY:     return lv_color_hex(0x2ECC71);
    case AI_PET_DIZZY:     return lv_color_hex(0xF39C12);
    case AI_PET_SLEEP:     return lv_color_hex(0x5C6B7A);
    case AI_PET_ERROR:     return lv_color_hex(0x7A7F85);
    default:               return lv_color_hex(0x3AA0FF);
    }
}

/* 16-vertex star: even indices are spikes, odd indices the inner notch. */
static void star_points(lv_point_t *pts, lv_point_t c, lv_coord_t r,
                        int16_t rot_deg, lv_coord_t ear)
{
    for (int i = 0; i < PET_POINTS; i++) {
        int16_t ang = (int16_t)((rot_deg + i * (360 / PET_POINTS)) % 360);
        int32_t rr;

        if ((i & 1) == 0) {
            rr = r;
            if (ear > 0) {
                /* Lengthen upward-pointing spikes: -sin() is > 0 when pointing up
                 * (screen y grows downward). */
                int32_t up = -(int32_t)lv_trigo_sin(ang);
                if (up > 0) {
                    rr += (ear * up) / LV_TRIGO_SIN_MAX;
                }
            }
        } else {
            rr = (r * 42) / 100;
        }

        pts[i].x = (lv_coord_t)(c.x + (lv_trigo_cos(ang) * rr) / LV_TRIGO_SIN_MAX);
        pts[i].y = (lv_coord_t)(c.y + (lv_trigo_sin(ang) * rr) / LV_TRIGO_SIN_MAX);
    }
}

static void draw_round(lv_draw_ctx_t *ctx, lv_point_t c, lv_coord_t w,
                       lv_coord_t h, lv_color_t color, lv_opa_t opa)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = opa;
    dsc.radius = LV_RADIUS_CIRCLE;
    dsc.border_width = 0;

    lv_area_t a = { c.x - w / 2, c.y - h / 2, c.x - w / 2 + w - 1,
                    c.y - h / 2 + h - 1 };
    lv_draw_rect(ctx, &dsc, &a);
}

static void draw_seg(lv_draw_ctx_t *ctx, lv_point_t a, lv_point_t b,
                     lv_color_t color, lv_coord_t width)
{
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.opa = LV_OPA_COVER;
    dsc.round_start = 1;
    dsc.round_end = 1;
    lv_draw_line(ctx, &dsc, &a, &b);
}

static void draw_arc_seg(lv_draw_ctx_t *ctx, lv_point_t c, lv_coord_t r,
                         int16_t a1, int16_t a2, lv_color_t color,
                         lv_coord_t width)
{
    if (r < 2) {
        return;
    }
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = color;
    dsc.width = width;
    dsc.opa = LV_OPA_COVER;
    dsc.rounded = 1;
    lv_draw_arc(ctx, &dsc, &c, r, a1, a2);
}

static void draw_face(lv_draw_ctx_t *ctx, lv_point_t c, lv_coord_t r)
{
    const lv_color_t fg = lv_color_white();
    const lv_coord_t eye_dx = (r * 30) / 100;
    const lv_coord_t eye_dy = -(r * 8) / 100;
    lv_coord_t eye_r = (r * 9) / 100;

    lv_point_t le = { c.x - eye_dx, c.y + eye_dy };
    lv_point_t re = { c.x + eye_dx, c.y + eye_dy };
    lv_point_t mc = { c.x, c.y + (r * 30) / 100 };

    bool blink = (s_expr == AI_PET_IDLE) && ((s_phase % BLINK_PERIOD) < BLINK_TICKS);

    switch (s_expr) {
    case AI_PET_LISTENING:
        eye_r = (r * 11) / 100;
        draw_round(ctx, le, eye_r * 2, eye_r * 2, fg, LV_OPA_COVER);
        draw_round(ctx, re, eye_r * 2, eye_r * 2, fg, LV_OPA_COVER);
        draw_round(ctx, mc, (r * 10) / 100, (r * 10) / 100, fg, LV_OPA_COVER);
        break;

    case AI_PET_THINKING:
        draw_round(ctx, le, eye_r, eye_r, fg, LV_OPA_COVER);
        draw_round(ctx, re, eye_r, eye_r, fg, LV_OPA_COVER);
        draw_seg(ctx, (lv_point_t){ mc.x - r / 8, mc.y },
                 (lv_point_t){ mc.x + r / 8, mc.y }, fg, 2);
        break;

    case AI_PET_SPEAKING: {
        draw_round(ctx, le, eye_r * 2, eye_r * 2, fg, LV_OPA_COVER);
        draw_round(ctx, re, eye_r * 2, eye_r * 2, fg, LV_OPA_COVER);
        /* Mouth height oscillates between closed and wide open. */
        lv_coord_t open = ((s_phase / 3) % 2) ? (r * 16) / 100 : (r * 5) / 100;
        draw_round(ctx, mc, (r * 16) / 100, open, fg, LV_OPA_COVER);
        break;
    }

    case AI_PET_HAPPY:
        /* ^ ^ eyes */
        draw_seg(ctx, (lv_point_t){ le.x - eye_r, le.y },
                 (lv_point_t){ le.x, le.y - eye_r }, fg, 2);
        draw_seg(ctx, (lv_point_t){ le.x, le.y - eye_r },
                 (lv_point_t){ le.x + eye_r, le.y }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x - eye_r, re.y },
                 (lv_point_t){ re.x, re.y - eye_r }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x, re.y - eye_r },
                 (lv_point_t){ re.x + eye_r, re.y }, fg, 2);
        draw_arc_seg(ctx, mc, (r * 18) / 100, 30, 150, fg, 2);
        break;

    case AI_PET_DIZZY:
        /* x x eyes */
        draw_seg(ctx, (lv_point_t){ le.x - eye_r, le.y - eye_r },
                 (lv_point_t){ le.x + eye_r, le.y + eye_r }, fg, 2);
        draw_seg(ctx, (lv_point_t){ le.x + eye_r, le.y - eye_r },
                 (lv_point_t){ le.x - eye_r, le.y + eye_r }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x - eye_r, re.y - eye_r },
                 (lv_point_t){ re.x + eye_r, re.y + eye_r }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x + eye_r, re.y - eye_r },
                 (lv_point_t){ re.x - eye_r, re.y + eye_r }, fg, 2);
        draw_arc_seg(ctx, mc, (r * 8) / 100, 0, 360, fg, 2);
        break;

    case AI_PET_SLEEP:
        /* closed eyes + Zzz on the upper right */
        draw_seg(ctx, (lv_point_t){ le.x - eye_r, le.y },
                 (lv_point_t){ le.x + eye_r, le.y }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x - eye_r, re.y },
                 (lv_point_t){ re.x + eye_r, re.y }, fg, 2);
        {
            lv_coord_t zx = c.x + (r * 55) / 100;
            lv_coord_t zy = c.y - (r * 65) / 100;
            lv_coord_t zs = r / 7;
            draw_seg(ctx, (lv_point_t){ zx, zy },
                     (lv_point_t){ zx + zs, zy }, fg, 2);
            draw_seg(ctx, (lv_point_t){ zx + zs, zy },
                     (lv_point_t){ zx, zy + zs }, fg, 2);
            draw_seg(ctx, (lv_point_t){ zx, zy + zs },
                     (lv_point_t){ zx + zs, zy + zs }, fg, 2);
        }
        break;

    case AI_PET_ERROR:
        /* slanted, worried eyes + frown */
        draw_seg(ctx, (lv_point_t){ le.x - eye_r, le.y - eye_r / 2 },
                 (lv_point_t){ le.x + eye_r, le.y + eye_r / 2 }, fg, 2);
        draw_seg(ctx, (lv_point_t){ re.x + eye_r, re.y - eye_r / 2 },
                 (lv_point_t){ re.x - eye_r, re.y + eye_r / 2 }, fg, 2);
        draw_arc_seg(ctx, mc, (r * 16) / 100, 210, 330, fg, 2);
        break;

    case AI_PET_IDLE:
    default:
        if (blink) {
            draw_seg(ctx, (lv_point_t){ le.x - eye_r, le.y },
                     (lv_point_t){ le.x + eye_r, le.y }, fg, 2);
            draw_seg(ctx, (lv_point_t){ re.x - eye_r, re.y },
                     (lv_point_t){ re.x + eye_r, re.y }, fg, 2);
        } else {
            /* Slight breathing: scale eyes with a slow sine. */
            lv_coord_t bump = (lv_trigo_sin((int16_t)((s_phase * 3) % 360)) *
                               eye_r) / LV_TRIGO_SIN_MAX;
            draw_round(ctx, le, eye_r * 2, eye_r * 2 + bump, fg, LV_OPA_COVER);
            draw_round(ctx, re, eye_r * 2, eye_r * 2 + bump, fg, LV_OPA_COVER);
        }
        draw_arc_seg(ctx, mc, (r * 16) / 100, 30, 150, fg, 2);
        break;
    }
}

static void pet_draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);

    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    lv_point_t c = { (coords.x1 + coords.x2) / 2, (coords.y1 + coords.y2) / 2 };

    lv_color_t color = expr_color(s_expr);
    int16_t rot = 0;
    lv_coord_t ear = 0;

    switch (s_expr) {
    case AI_PET_THINKING:
        rot = (int16_t)((s_phase * 3) % 360);
        break;
    case AI_PET_DIZZY:
        rot = (int16_t)((lv_trigo_sin((int16_t)((s_phase * 11) % 360)) * 10) /
                        LV_TRIGO_SIN_MAX);
        break;
    case AI_PET_LISTENING:
        ear = s_radius / 4;
        break;
    default:
        break;
    }

    /* Soft glow behind the body. */
    lv_point_t glow[PET_POINTS];
    star_points(glow, c, s_radius + s_radius / 8, rot, ear);
    lv_draw_rect_dsc_t glow_dsc;
    lv_draw_rect_dsc_init(&glow_dsc);
    glow_dsc.bg_color = color;
    glow_dsc.bg_opa = LV_OPA_20;
    glow_dsc.border_width = 0;
    lv_draw_polygon(ctx, &glow_dsc, glow, PET_POINTS);

    /* Body. */
    lv_point_t body[PET_POINTS];
    star_points(body, c, s_radius, rot, ear);
    lv_draw_rect_dsc_t body_dsc;
    lv_draw_rect_dsc_init(&body_dsc);
    body_dsc.bg_color = color;
    body_dsc.bg_opa = LV_OPA_COVER;
    body_dsc.border_width = 0;
    lv_draw_polygon(ctx, &body_dsc, body, PET_POINTS);

    draw_face(ctx, c, s_radius);
}

static void pet_tick_cb(lv_timer_t *t)
{
    (void)t;
    s_phase++;
    if (s_pet != NULL) {
        lv_obj_invalidate(s_pet);
    }
}

esp_err_t ai_pet_init(lv_obj_t *parent, lv_coord_t cx, lv_coord_t cy,
                      lv_coord_t radius)
{
    if (parent == NULL || radius < 8) {
        return ESP_ERR_INVALID_ARG;
    }

    s_radius = radius;
    s_expr = AI_PET_IDLE;
    s_phase = 0;

    s_pet = lv_obj_create(parent);
    if (s_pet == NULL) {
        return ESP_ERR_NO_MEM;
    }
    lv_obj_set_size(s_pet, radius * 2, radius * 2);
    lv_obj_set_pos(s_pet, cx - radius, cy - radius);
    lv_obj_set_style_bg_opa(s_pet, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_pet, 0, 0);
    lv_obj_set_style_pad_all(s_pet, 0, 0);
    lv_obj_clear_flag(s_pet, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_pet, pet_draw_cb, LV_EVENT_DRAW_MAIN, NULL);

    if (s_timer == NULL) {
        s_timer = lv_timer_create(pet_tick_cb, PET_TICK_MS, NULL);
        if (s_timer == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    ESP_LOGI(TAG, "pet ready r=%d at (%d,%d)", (int)radius, (int)cx, (int)cy);
    return ESP_OK;
}

void ai_pet_set_expr(ai_pet_expr_t expr)
{
    if (expr >= AI_PET_EXPR_COUNT) {
        return;
    }
    if (expr != s_expr) {
        s_expr = expr;
        s_phase = 0;  /* restart phase so animations start from a known point */
        if (s_pet != NULL) {
            lv_obj_invalidate(s_pet);
        }
    }
}

ai_pet_expr_t ai_pet_expr(void)
{
    return s_expr;
}

void ai_pet_refresh(void)
{
    if (s_pet != NULL) {
        lv_obj_invalidate(s_pet);
    }
}