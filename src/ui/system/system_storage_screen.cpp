#include "system_storage_screen.h"

#include <new>
#include <stdint.h>

#include "../shared/ui_theme.h"
#include "../student/student_idle_guard.h"

namespace banco_ui {
namespace {

constexpr uint32_t BLUE_SOLID = 0x1D4ED8;
constexpr uint32_t BLUE_PRESSED = 0x1E3A8A;
constexpr uint32_t SLATE_SOLID = 0x475569;
constexpr uint32_t SLATE_PRESSED = 0x334155;

struct StorageState {
    SystemStorageActions actions{nullptr, nullptr};
};

lv_obj_t *add_button(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y,
                     lv_coord_t w, lv_coord_t h, uint32_t color, uint32_t pressed)
{
    lv_obj_t *button = create_button(parent, text);
    lv_obj_set_size(button, w, h);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    return button;
}

// 512 KB, 3.5 MB, 12 MB, 14.8 GB...
void format_size(char *out, size_t size, uint32_t kb)
{
    const uint64_t value = kb;
    if (value >= 1024ULL * 1024ULL) {
        const unsigned tenths = static_cast<unsigned>(value * 10ULL / (1024ULL * 1024ULL));
        lv_snprintf(out, size, "%u.%u GB", tenths / 10, tenths % 10);
    } else if (value >= 10ULL * 1024ULL) {
        lv_snprintf(out, size, "%u MB", static_cast<unsigned>(value / 1024ULL));
    } else if (value >= 1024ULL) {
        const unsigned tenths = static_cast<unsigned>(value * 10ULL / 1024ULL);
        lv_snprintf(out, size, "%u.%u MB", tenths / 10, tenths % 10);
    } else {
        lv_snprintf(out, size, "%u KB", static_cast<unsigned>(value));
    }
}

void build_card(lv_obj_t *screen, lv_coord_t x, const char *title, const SystemStorageVolume &volume)
{
    lv_obj_t *card = create_panel(screen, 368, 196);
    lv_obj_set_pos(card, x, 92);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    const uint32_t total = volume.total_kb;
    const uint32_t used = volume.used_kb > total ? total : volume.used_kb;
    const bool usable = volume.ready && total > 0;
    const unsigned percent = usable ? static_cast<unsigned>(static_cast<uint64_t>(used) * 100ULL / total) : 0;
    uint32_t vivid = COLOR_GREEN;
    uint32_t pale = COLOR_GREEN_PALE;
    if (!volume.ready) { vivid = COLOR_MUTED; pale = COLOR_BUTTON_SECONDARY; }
    else if (percent >= 90) { vivid = COLOR_RED; pale = COLOR_RED_PALE; }
    else if (percent >= 70) { vivid = COLOR_GOLD; pale = COLOR_GOLD_PALE; }
    lv_obj_set_style_border_color(card, lv_color_hex(volume.ready ? vivid : COLOR_BORDER), 0);

    lv_obj_t *heading = create_label(card, title, COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 328);
    lv_obj_set_pos(heading, 20, 14);

    lv_obj_t *chip = lv_obj_create(card);
    lv_obj_remove_style_all(chip);
    lv_obj_set_size(chip, 120, 34);
    lv_obj_set_pos(chip, 228, 102);
    lv_obj_set_style_radius(chip, 17, 0);
    lv_obj_set_style_bg_color(chip, lv_color_hex(pale), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 2, 0);
    lv_obj_set_style_border_color(chip, lv_color_hex(vivid), 0);
    lv_obj_clear_flag(chip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *chip_label = create_label(chip, volume.ready ? "Lista" : "No detectada", vivid);
    set_single_line_label(chip_label, 108);
    lv_obj_set_style_text_align(chip_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(chip_label);

    lv_obj_t *bar = lv_bar_create(card);
    lv_obj_set_size(bar, 328, 32);
    lv_obj_set_pos(bar, 20, 62);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, static_cast<int32_t>(percent), LV_ANIM_OFF);
    lv_obj_set_style_radius(bar, 16, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 16, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COLOR_BUTTON_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(vivid), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, percent == 0 ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_INDICATOR);

    char text[64];
    char used_text[16];
    char total_text[16];
    char free_text[16];
    if (usable) {
        lv_snprintf(text, sizeof(text), "%u %% usado", percent);
    } else {
        lv_snprintf(text, sizeof(text), "%s", volume.ready ? "Sin datos" : "Sin lectura");
    }
    lv_obj_t *percent_label = create_label(card, text, usable ? vivid : COLOR_MUTED);
    lv_obj_set_style_text_font(percent_label, ui_title_font(), 0);
    set_single_line_label(percent_label, 200);
    lv_obj_set_pos(percent_label, 20, 104);

    if (usable) {
        format_size(used_text, sizeof(used_text), used);
        format_size(total_text, sizeof(total_text), total);
        format_size(free_text, sizeof(free_text), total - used);
        lv_snprintf(text, sizeof(text), "Usado %s de %s", used_text, total_text);
        lv_obj_t *line1 = create_label(card, text, COLOR_TEXT);
        set_single_line_label(line1, 328);
        lv_obj_set_pos(line1, 20, 138);
        lv_snprintf(text, sizeof(text), "Libre: %s", free_text);
        lv_obj_t *line2 = create_label(card, text, COLOR_MUTED);
        set_single_line_label(line2, 328);
        lv_obj_set_pos(line2, 20, 160);
    }
}

void action_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *s = static_cast<StorageState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    if (s == nullptr || s->actions.action == nullptr) return;
    const intptr_t code = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    s->actions.action(static_cast<SystemStorageAction>(code), s->actions.context);
}

void idle_timeout(void *context)
{
    auto *s = static_cast<StorageState *>(context);
    if (s != nullptr && s->actions.action != nullptr)
        s->actions.action(SystemStorageAction::TIMEOUT, s->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *s = static_cast<StorageState *>(lv_event_get_user_data(event));
    if (s == nullptr) return;
    s->~StorageState();
    lv_mem_free(s);
}

void bind(lv_obj_t *button, StorageState *s, SystemStorageAction action)
{
    lv_obj_set_user_data(button, s);
    lv_obj_add_event_cb(button, action_event, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(action)));
}

} // namespace

lv_obj_t *create_system_storage_screen(lv_obj_t *screen, const SystemStorageInfo &info,
                                       SystemStorageActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);

    void *memory = lv_mem_alloc(sizeof(StorageState));
    if (memory == nullptr) return screen;
    auto *s = new (memory) StorageState();
    s->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, s);

    lv_obj_t *heading = create_label(screen, "Almacenamiento", COLOR_TEXT);
    lv_obj_set_style_text_font(heading, ui_title_font(), 0);
    set_single_line_label(heading, 752);
    lv_obj_set_pos(heading, 24, 52);

    build_card(screen, 24, "Memoria interna", info.internal_memory);
    build_card(screen, 408, "Tarjeta microSD", info.sd_card);

    // Two quiet chips (body font) instead of one large gold line.
    char text[48];
    for (int i = 0; i < 2; ++i) {
        const unsigned value = static_cast<unsigned>(i == 0 ? info.students_saved : info.movements_saved);
        lv_snprintf(text, sizeof(text), i == 0 ? "Alumnos guardados: %u" : "Movimientos: %u", value);
        lv_obj_t *chip = lv_obj_create(screen);
        lv_obj_remove_style_all(chip);
        lv_obj_set_size(chip, 368, 32);
        lv_obj_set_pos(chip, i == 0 ? 24 : 408, 298);
        lv_obj_set_style_radius(chip, 16, 0);
        lv_obj_set_style_bg_color(chip, lv_color_hex(COLOR_BUTTON_SECONDARY), 0);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(chip, 1, 0);
        lv_obj_set_style_border_color(chip, lv_color_hex(COLOR_BORDER), 0);
        lv_obj_clear_flag(chip, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *counts = create_label(chip, text, COLOR_TEXT);
        set_single_line_label(counts, 344);
        lv_obj_set_style_text_align(counts, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(counts);
    }

    lv_obj_t *check = add_button(screen, "Revisar microSD", 24, 342, 368, 52, BLUE_SOLID, BLUE_PRESSED);
    lv_obj_set_style_text_font(lv_obj_get_child(check, 0), ui_title_font(), 0);
    bind(check, s, SystemStorageAction::CHECK);
    lv_obj_t *refresh = add_button(screen, "Actualizar cifras", 408, 342, 368, 52, COLOR_BUTTON_SECONDARY, COLOR_BLUE_PALE);
    lv_obj_set_style_text_font(lv_obj_get_child(refresh, 0), ui_title_font(), 0);
    bind(refresh, s, SystemStorageAction::REFRESH);

    lv_obj_t *back = add_button(screen, "Regresar", 24, 400, 160, 44, BLUE_SOLID, BLUE_PRESSED);
    bind(back, s, SystemStorageAction::BACK);

    start_student_idle_guard(screen, 196, 404, 350, idle_timeout, s);
    return screen;
}

} // namespace banco_ui
