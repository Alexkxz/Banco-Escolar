#pragma once

#include "lvgl.h"

namespace banco_ui {

// Light / dark palette. COLOR_* are tokens that read the active palette when they are used, so
// keep them as ThemeColor in tables (converting to uint32_t at static init would freeze them).
enum class ColorToken : uint8_t {
    BACKGROUND, SURFACE, BUTTON_SECONDARY, BUTTON_PRESSED, BUTTON_DISABLED, NAVY_SURFACE, NAVY, BLUE, GOLD, GREEN, RED, TEXT, MUTED, BORDER, BLUE_PALE, GOLD_PALE, GREEN_PALE, RED_PALE, COUNT
};
uint32_t theme_value(ColorToken token);
void set_light_theme(bool light);
bool light_theme();

struct ThemeColor {
    ColorToken token;
    operator uint32_t() const { return theme_value(token); }
};

constexpr ThemeColor COLOR_BACKGROUND{ColorToken::BACKGROUND};
constexpr ThemeColor COLOR_SURFACE{ColorToken::SURFACE};
constexpr ThemeColor COLOR_BUTTON_SECONDARY{ColorToken::BUTTON_SECONDARY};
constexpr ThemeColor COLOR_BUTTON_PRESSED{ColorToken::BUTTON_PRESSED};
constexpr ThemeColor COLOR_BUTTON_DISABLED{ColorToken::BUTTON_DISABLED};
constexpr ThemeColor COLOR_NAVY_SURFACE{ColorToken::NAVY_SURFACE};
constexpr ThemeColor COLOR_NAVY{ColorToken::NAVY}; // Legacy name used for primary text.
constexpr ThemeColor COLOR_BLUE{ColorToken::BLUE};
constexpr ThemeColor COLOR_GOLD{ColorToken::GOLD};
constexpr ThemeColor COLOR_GREEN{ColorToken::GREEN};
constexpr ThemeColor COLOR_RED{ColorToken::RED};
constexpr ThemeColor COLOR_TEXT{ColorToken::TEXT};
constexpr ThemeColor COLOR_MUTED{ColorToken::MUTED};
constexpr ThemeColor COLOR_BORDER{ColorToken::BORDER};
constexpr ThemeColor COLOR_BLUE_PALE{ColorToken::BLUE_PALE};
constexpr ThemeColor COLOR_GOLD_PALE{ColorToken::GOLD_PALE};
constexpr ThemeColor COLOR_GREEN_PALE{ColorToken::GREEN_PALE};
constexpr ThemeColor COLOR_RED_PALE{ColorToken::RED_PALE};

void style_screen(lv_obj_t *screen);
const lv_font_t *ui_body_font();
const lv_font_t *ui_title_font();
const lv_font_t *ui_large_font(); // 32 px con acentos: mensajes grandes
lv_obj_t *create_panel(lv_obj_t *parent, lv_coord_t width, lv_coord_t height);
lv_obj_t *create_label(lv_obj_t *parent, const char *text,
                       uint32_t color = COLOR_TEXT);
void set_single_line_label(lv_obj_t *label, lv_coord_t width);
// Person names (up to about 40 characters): sets the text using as many lines as fit in
// max_height, switching to the 16 px font when the current one needs more, and only then
// cuts the end with "...". Set the preferred font before calling.
void set_name_label(lv_obj_t *label, const char *text, lv_coord_t width, lv_coord_t max_height);

// Centered content of a menu badge: the art icon for a known code ("CTA", "ENT", "WIF"...), else the text.
// `color` is only used for the text fallback.
lv_obj_t *add_badge_mark(lv_obj_t *badge, const char *code, uint32_t color);

// An art image centered in `parent` (nullptr-safe).
lv_obj_t *add_art_image(lv_obj_t *parent, const lv_img_dsc_t *image);
lv_obj_t *create_button(lv_obj_t *parent, const char *text,
                        bool primary = false);
// create_button() keeps a transparent fill except when disabled; this gives it a solid one.
void make_button_solid(lv_obj_t *button);
// Call once after building a screen so solid buttons have readable text on the first frame.
void refresh_button_contrast(lv_obj_t *root);
// Paginator arrows: blue when usable, pale gray when there is no other page.
void style_pager_button(lv_obj_t *button);
void create_page_heading(lv_obj_t *screen, const char *title,
                         const char *subtitle = nullptr);
void create_confirmation_notice(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                                lv_coord_t width, lv_coord_t height);

} // namespace banco_ui
