#include "ui_theme.h"

#include "settings.h"

typedef struct {
    uint32_t bg;     /* dark, clearly-tinted background (RGB888) */
    uint32_t text;   /* readable text on bg */
    uint32_t accent; /* vivid accent for highlights */
} ui_theme_palette_t;

static const ui_theme_palette_t s_themes[UI_THEME_COUNT] = {
    { 0x4A1520, 0xF2E5E6, 0xE53935 }, /* 红 red    */
    { 0x4A2E0A, 0xF5ECE0, 0xFB8C00 }, /* 橙 orange */
    { 0x3E3A0A, 0xF2EFE0, 0xFBC02D }, /* 黄 yellow */
    { 0x123A1A, 0xE3F0E5, 0x43A047 }, /* 绿 green  */
    { 0x0F3A3E, 0xE0F0F2, 0x00ACC1 }, /* 青 cyan   */
    { 0x142A4A, 0xE3E9F5, 0x1E88E5 }, /* 蓝 blue   */
    { 0x2E1A4A, 0xEEE4F5, 0x8E24AA }, /* 紫 purple */
    { 0x000000, 0xF5F5F5, 0xFFFFFF }, /* 黑 black  */
    { 0xF5F5F5, 0x212121, 0x1565C0 }, /* 白 white  */
};

static const char *const s_names[UI_THEME_COUNT] = {
    "红", "橙", "黄", "绿", "青", "蓝", "紫", "黑", "白",
};

/* Runtime-only for now; wire to svc_settings (ui.theme) once NVS is ready. */
static ui_theme_id_t s_theme = UI_THEME_BLUE;

ui_theme_id_t ui_theme_get(void)
{
    return s_theme;
}

void ui_theme_set(ui_theme_id_t id)
{
    if (id < UI_THEME_COUNT) {
        s_theme = id;
        settings_set_u8("ui.theme", (uint8_t)id);
    }
}

void ui_theme_init(void)
{
    uint8_t v = 0;
    if (settings_get_u8("ui.theme", &v) == ESP_OK && v < UI_THEME_COUNT) {
        s_theme = (ui_theme_id_t)v;
    }
}

ui_theme_id_t ui_theme_next(ui_theme_id_t id)
{
    return (ui_theme_id_t)((id + 1) % UI_THEME_COUNT);
}

const char *ui_theme_name(ui_theme_id_t id)
{
    if (id >= UI_THEME_COUNT) {
        return "?";
    }
    return s_names[id];
}

lv_color_t ui_theme_bg(void)
{
    return lv_color_hex(s_themes[s_theme].bg);
}

lv_color_t ui_theme_text(void)
{
    return lv_color_hex(s_themes[s_theme].text);
}

lv_color_t ui_theme_accent(void)
{
    return lv_color_hex(s_themes[s_theme].accent);
}

/* Auto-contrast text color on the accent (for button labels). */
lv_color_t ui_theme_on_accent(void)
{
    uint32_t c = s_themes[s_theme].accent;
    uint32_t r = (c >> 16) & 0xFF;
    uint32_t g = (c >> 8) & 0xFF;
    uint32_t b = c & 0xFF;
    uint32_t lum = (r * 299 + g * 587 + b * 114) / 1000;
    return lum > 140 ? lv_color_hex(0x212121) : lv_color_hex(0xFFFFFF);
}
