#include "ui_theme.h"
#include "../art/art_images.h"

#include <string.h>

namespace banco_ui {

namespace {

// Same order as ColorToken.
constexpr uint32_t DARK_PALETTE[] = {
    0x0B1220, 0x14243B, 0x1E3654, 0x2B4A70, 0x263A53, 0x0B1220, 0xF4F7FC, 0x3B82F6, 0xD8AD55, 0x3DBB78, 0xF06470, 0xF4F7FC, 0xAAB9CD, 0x2B4260, 0x1B3A61, 0x3C3425, 0x183B31, 0x422831
};
constexpr uint32_t LIGHT_PALETTE[] = {
    0xEEF4FB, 0xFFFFFF, 0xE3ECF8, 0xC7D9F2, 0xD5DCE6, 0xDCE6F5, 0x102A4C, 0x2563EB, 0x92660A, 0x15803D, 0xC62828, 0x102A4C, 0x51627A, 0xC3D2E6, 0xDBEAFE, 0xFCEFC7, 0xDCFCE7, 0xFDE2E4
};
static_assert(sizeof(DARK_PALETTE) == static_cast<size_t>(ColorToken::COUNT) * sizeof(uint32_t),
              "dark palette size");
static_assert(sizeof(LIGHT_PALETTE) == sizeof(DARK_PALETTE), "light palette size");

bool g_light = true; // decided default: light

// Buttons painted with a dark solid color need white text in both themes. Labels without a
// local text color inherit it from the button.
char g_contrast_marker = 0; // identifies the buttons made by create_button()

bool needs_text_color(lv_obj_t *button, lv_color_t &color)
{
    uint32_t wanted = theme_value(ColorToken::TEXT);
    if (lv_obj_get_style_bg_opa(button, LV_PART_MAIN) >= LV_OPA_50 &&
        lv_color_brightness(lv_obj_get_style_bg_color(button, LV_PART_MAIN)) < 140)
        wanted = 0xFFFFFF;
    if (lv_obj_has_state(button, LV_STATE_DISABLED)) wanted = theme_value(ColorToken::MUTED);
    color = lv_color_hex(wanted);
    return lv_obj_get_style_text_color(button, LV_PART_MAIN).full != color.full;
}

void apply_text_color(lv_obj_t *button)
{
    lv_color_t color;
    if (needs_text_color(button, color))
        lv_obj_set_style_text_color(button, color, LV_PART_MAIN);
}

void contrast_async(void *button) { apply_text_color(static_cast<lv_obj_t *>(button)); }

// LVGL only sends STYLE_CHANGED for layout properties, not for bg color/opacity or state
// changes, so those are caught when the button is drawn. Styles cannot change while
// rendering, hence the async call.
void button_contrast_event(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_STYLE_CHANGED) {
        apply_text_color(button);
    } else if (code == LV_EVENT_DRAW_MAIN_BEGIN) {
        lv_color_t color;
        if (needs_text_color(button, color)) {
            lv_async_call_cancel(contrast_async, button);
            lv_async_call(contrast_async, button);
        }
    } else if (code == LV_EVENT_DELETE) {
        lv_async_call_cancel(contrast_async, button);
    }
}

} // namespace

uint32_t theme_value(ColorToken token)
{
    const uint8_t index = static_cast<uint8_t>(token);
    return g_light ? LIGHT_PALETTE[index] : DARK_PALETTE[index];
}

void set_light_theme(bool light) { g_light = light; }
bool light_theme() { return g_light; }

void style_screen(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    lv_obj_remove_style_all(screen);
    lv_obj_set_size(screen, 800, 480);
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
}

const lv_font_t *ui_body_font()
{
    return &banco_escolar_font_16;
}

const lv_font_t *ui_large_font()
{
    return &banco_escolar_font_32;
}

const lv_font_t *ui_title_font()
{
    return &banco_escolar_font_26;
}

lv_obj_t *create_panel(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    if (parent == nullptr) return nullptr;
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, width, height);
    lv_obj_set_style_bg_color(panel, lv_color_hex(COLOR_SURFACE), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(COLOR_BORDER), 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_radius(panel, 18, 0);
    lv_obj_set_style_pad_all(panel, 16, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    return panel;
}

lv_obj_t *create_label(lv_obj_t *parent, const char *text, uint32_t color)
{
    if (parent == nullptr) return nullptr;
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text != nullptr ? text : "");
    // Primary text inside a button is left to inherit, so it can follow the button's fill.
    // On other dark solid fills (badges, step circles) primary text turns white.
    const bool primary_text = color == theme_value(ColorToken::TEXT);
    if (primary_text && lv_obj_get_style_bg_opa(parent, LV_PART_MAIN) >= LV_OPA_50 &&
        lv_color_brightness(lv_obj_get_style_bg_color(parent, LV_PART_MAIN)) < 140 &&
        !lv_obj_check_type(parent, &lv_btn_class))
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
    else if (!(primary_text && lv_obj_check_type(parent, &lv_btn_class)))
        lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(label, ui_body_font(), 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    return label;
}

void set_single_line_label(lv_obj_t *label, lv_coord_t width)
{
    if (label == nullptr) return;
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
}

namespace {

uint32_t wrapped_lines(const char *text, const lv_font_t *font, lv_coord_t width)
{
    const lv_coord_t space = lv_txt_get_width(" ", 1, font, 0, LV_TEXT_FLAG_NONE);
    uint32_t lines = 1;
    lv_coord_t used = 0;
    const char *p = text;
    while (*p != '\0') {
        const char *end = p;
        while (*end != '\0' && *end != ' ') ++end;
        lv_coord_t w = lv_txt_get_width(p, static_cast<uint32_t>(end - p), font, 0, LV_TEXT_FLAG_NONE);
        if (used > 0 && used + space + w > width) { ++lines; used = 0; }
        else if (used > 0) used = static_cast<lv_coord_t>(used + space);
        while (w > width) { ++lines; w = static_cast<lv_coord_t>(w - width); } // very long word
        used = static_cast<lv_coord_t>(used + w);
        p = end;
        while (*p == ' ') ++p;
    }
    return lines;
}

} // namespace

lv_obj_t *add_art_image(lv_obj_t *parent, const lv_img_dsc_t *image)
{
    if (parent == nullptr || image == nullptr) return nullptr;
    lv_obj_t *img = lv_img_create(parent);
    lv_img_set_src(img, image);
    lv_obj_clear_flag(img, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_center(img);
    return img;
}

lv_obj_t *add_badge_mark(lv_obj_t *badge, const char *code, uint32_t color)
{
    if (badge == nullptr || code == nullptr) return nullptr;
    static const struct { const char *code; const lv_img_dsc_t *image; } ICONS[] = {
        {"CTA", &art::icono_mi_cuenta}, {"ENT", &art::icono_registrar_entrada},
        {"PRG", &art::icono_mi_progreso}, {"SAL", &art::icono_registrar_salida},
        {"MET", &art::icono_mis_metas}, {"LOG", &art::icono_logros},
        {"ACT", &art::icono_actividades}, {"ALU", &art::icono_alumnos},
        {"A$", &art::icono_finanzas}, {"NFC", &art::icono_tarjetas_nfc},
        {"WIF", &art::icono_wifi}, {"HOR", &art::icono_hora},
        {"TEM", &art::icono_tema}, {"ALM", &art::icono_almacenamiento},
        {"CFG", &art::icono_configuracion}, {"OTA", &art::icono_actualizaciones}, {"DEV", &art::icono_desarrollo},
        {"TRF", &art::icono_transferir}, {"MOD", &art::icono_modificar_datos},
        {"EVA", &art::icono_evaluacion}, {"RES", &art::icono_respaldos},
        {"CFO", &art::icono_campos_formativos}, {"ASG", &art::icono_asignaturas},
    };
    for (const auto &icon : ICONS)
        if (strcmp(icon.code, code) == 0) return add_art_image(badge, icon.image);
    lv_obj_t *label = create_label(badge, code, color);
    lv_obj_set_style_text_font(label, ui_body_font(), 0);
    lv_obj_center(label);
    return label;
}

void set_name_label(lv_obj_t *label, const char *text, lv_coord_t width, lv_coord_t max_height)
{
    if (label == nullptr) return;
    char base[112];
    lv_snprintf(base, sizeof(base), "%s", text != nullptr ? text : "");
    size_t len = strlen(base);
    if (len == sizeof(base) - 1) // a cut may have split a UTF-8 character
        while (len > 0 && (static_cast<uint8_t>(base[len]) & 0xC0) == 0x80) base[len--] = '\0';

    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    auto line_limit = [&](const lv_font_t *f) {
        const lv_coord_t line = static_cast<lv_coord_t>(lv_font_get_line_height(f));
        return static_cast<uint32_t>(LV_MAX(1, max_height / line));
    };
    if (wrapped_lines(base, font, width) > line_limit(font)) {
        font = ui_body_font();
        lv_obj_set_style_text_font(label, font, 0);
    }
    const uint32_t limit = line_limit(font);

    char shown[120];
    lv_snprintf(shown, sizeof(shown), "%s", base);
    while (len > 0 && wrapped_lines(shown, font, width) > limit) { // drop whole characters
        do { --len; } while (len > 0 && (static_cast<uint8_t>(base[len]) & 0xC0) == 0x80);
        size_t cut = len;
        while (cut > 0 && base[cut - 1] == ' ') --cut;
        lv_snprintf(shown, sizeof(shown), "%.*s...", static_cast<int>(cut), base);
    }
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, width);
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_label_set_text(label, shown);
}

lv_obj_t *create_button(lv_obj_t *parent, const char *text, bool primary)
{
    if (parent == nullptr) return nullptr;
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button,
        lv_color_hex(primary ? COLOR_BLUE : COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button,
        lv_color_hex(primary ? COLOR_BUTTON_PRESSED : COLOR_BLUE_PALE),
        LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(COLOR_BUTTON_DISABLED),
                              LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER,
                            LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_set_style_border_color(button,
        lv_color_hex(primary ? COLOR_BLUE : COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_color(button, lv_color_hex(COLOR_BORDER),
                                  LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_set_style_border_width(button, primary ? 0 : 1, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(button, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(button, 10, LV_PART_MAIN);
    lv_obj_set_style_text_color(button, lv_color_hex(COLOR_TEXT), LV_PART_MAIN);
    lv_obj_add_event_cb(button, button_contrast_event, LV_EVENT_ALL, &g_contrast_marker);
    lv_obj_t *label = create_label(button, text, COLOR_TEXT);
    if (label != nullptr) {
        lv_obj_center(label);
    }
    return button;
}

void make_button_solid(lv_obj_t *button)
{
    if (button == nullptr) return;
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_PRESSED);
}

void refresh_button_contrast(lv_obj_t *root)
{
    if (root == nullptr) return;
    if (lv_obj_get_event_user_data(root, button_contrast_event) == &g_contrast_marker)
        apply_text_color(root);
    const uint32_t count = lv_obj_get_child_cnt(root);
    for (uint32_t i = 0; i < count; ++i)
        refresh_button_contrast(lv_obj_get_child(root, static_cast<int32_t>(i)));
}

void style_pager_button(lv_obj_t *button)
{
    if (button == nullptr) return;
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1E3A8A), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(button, lv_color_hex(theme_value(ColorToken::BUTTON_DISABLED)),
                              LV_PART_MAIN | LV_STATE_DISABLED);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
}

void create_page_heading(lv_obj_t *screen, const char *title, const char *subtitle)
{
    if (screen == nullptr) return;
    lv_obj_t *heading = create_label(screen, title, COLOR_NAVY);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 744);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 28, 52);
    if (subtitle != nullptr && subtitle[0] != '\0') {
        lv_obj_t *detail = create_label(screen, subtitle, COLOR_MUTED);
        set_single_line_label(detail, 744);
        lv_obj_align(detail, LV_ALIGN_TOP_LEFT, 30, 84);
    }
}

void create_confirmation_notice(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                               lv_coord_t width, lv_coord_t height)
{
    if (parent == nullptr) return;
    lv_obj_t *notice = create_panel(parent, width, height);
    lv_obj_set_pos(notice, x, y);
    lv_obj_set_style_bg_color(notice, lv_color_hex(COLOR_GOLD_PALE), 0);
    lv_obj_set_style_border_color(notice, lv_color_hex(COLOR_GOLD), 0);
    lv_obj_t *lock = add_art_image(notice, &art::icono_candado);
    lv_img_set_zoom(lock, 128); // 64 px art shown at 32 px
    lv_obj_align(lock, LV_ALIGN_TOP_LEFT, -16, -16); // zoom pivots on the center of the 64 px box
    lv_obj_t *title = create_label(notice, "Confirmación por PIN requerida", COLOR_NAVY);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 40, 0);
    lv_obj_t *body = create_label(notice,
        "Se habilitará al conectar autenticación autorizada.", COLOR_MUTED);
    lv_obj_set_width(body, width - 88);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 40, 28);
}

} // namespace banco_ui
