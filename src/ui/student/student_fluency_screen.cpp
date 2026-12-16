#include "student_fluency_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_chart_common.h"

namespace banco_ui {
namespace {

using namespace student_chart;

// Read the theme colors when used (they differ between light and dark).
uint32_t level_palette(int index)
{
    if (index == 0) return COLOR_RED;
    if (index == 1) return 0xF59E0B;
    if (index == 2) return COLOR_GREEN;
    if (index == 3) return COLOR_BLUE; // Avanzado
    return COLOR_MUTED;                // 4: this grade has no level table
}

struct FluencyState {
    StudentFluencyActions actions{nullptr, nullptr};
};

uint32_t level_color(uint8_t level)
{
    return level_palette(level > 4 ? 4 : level);
}

void forward_event(Event event, void *context)
{
    auto *state = static_cast<FluencyState *>(context);
    if (state == nullptr || state->actions.action == nullptr) return;
    StudentFluencyAction action = StudentFluencyAction::BACK;
    switch (event) {
    case Event::PREVIOUS_MONTH: action = StudentFluencyAction::PREVIOUS_MONTH; break;
    case Event::NEXT_MONTH: action = StudentFluencyAction::NEXT_MONTH; break;
    case Event::TIMEOUT: action = StudentFluencyAction::TIMEOUT; break;
    default: break;
    }
    state->actions.action(action, state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<FluencyState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~FluencyState(); lv_mem_free(state); }
}

} // namespace

lv_obj_t *create_student_fluency_screen(lv_obj_t *screen, const StudentFluencyInfo &info,
                                        StudentFluencyActions actions)
{
    if (screen == nullptr) return nullptr;

    void *memory = lv_mem_alloc(sizeof(FluencyState));
    FluencyState *state = nullptr;
    if (memory != nullptr) {
        state = new (memory) FluencyState();
        state->actions = actions;
        lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);
    }

    Spec spec{};
    spec.title = "Fluidez lectora";
    spec.month_text = info.month_text;
    spec.empty_text = "Aún no hay lecturas este mes";

    const uint8_t total = info.records != nullptr ? info.record_count : 0;
    const uint8_t shown = total > MAX_BARS ? MAX_BARS : total;
    const uint8_t first = static_cast<uint8_t>(total - shown);

    uint16_t best = 0;
    bool has_best = false;
    for (uint8_t i = 0; i < total; ++i)
        if (!info.records[i].missing && info.records[i].ppm >= best) {
            best = info.records[i].ppm;
            has_best = true;
        }

    spec.summary[0].caption = "ÚLTIMA";
    spec.summary[1].caption = "MEJOR";
    spec.summary[2].caption = "NIVEL";
    spec.summary[0].color = COLOR_BLUE;
    spec.summary[1].color = COLOR_GOLD;
    for (uint8_t i = 0; i < 2; ++i)
        lv_snprintf(spec.summary[i].value, sizeof(spec.summary[i].value), "Sin dato");
    if (total > 0 && !info.records[total - 1].missing)
        lv_snprintf(spec.summary[0].value, sizeof(spec.summary[0].value), "%u PPM",
                    static_cast<unsigned>(info.records[total - 1].ppm));
    if (has_best)
        lv_snprintf(spec.summary[1].value, sizeof(spec.summary[1].value), "%u PPM",
                    static_cast<unsigned>(best));
    spec.summary[2].color = COLOR_MUTED;
    lv_snprintf(spec.summary[2].value, sizeof(spec.summary[2].value), "Sin dato");
    for (uint8_t i = total; i > 0; --i) { // level of the latest real measurement
        if (info.records[i - 1].missing) continue;
        spec.summary[2].color = level_color(info.records[i - 1].level);
        { // same level as the colored bar of that measurement (the month shown, not the whole history)
            static const char *const WORDS[5] = {"Requiere apoyo", "Se acerca", "Est\xC3\xA1ndar", "Avanzado", "Sin niveles"};
            const uint8_t level = info.records[i - 1].level;
            lv_snprintf(spec.summary[2].value, sizeof(spec.summary[2].value), "%s", WORDS[level > 4 ? 4 : level]);
        }
        break;
    }

    spec.bar_count = shown;
    if (info.sample >= 1 && info.sample <= 5) {
        // 1 cards (14), 2 rings (15), 3 goal bars (11), 4 line (12), 5 rows (13)
        spec.style = static_cast<uint8_t>(info.sample <= 2 ? 13 + info.sample : 8 + info.sample);
        spec.cut_near = info.cut_near;
        spec.cut_standard = info.cut_standard;
        spec.cut_advanced = info.cut_advanced;
    }
    for (uint8_t i = 0; i < shown; ++i) {
        const StudentFluencyRecord &record = info.records[first + i];
        if (record.missing)
            lv_snprintf(spec.bars[i].value, sizeof(spec.bars[i].value), "Sin dato");
        else
            lv_snprintf(spec.bars[i].value, sizeof(spec.bars[i].value), "%u",
                        static_cast<unsigned>(record.ppm));
        spec.bars[i].unavailable = record.missing;
        spec.bars[i].date = record.date;
        spec.bars[i].magnitude = record.missing ? 0 : record.ppm;
        spec.bars[i].color = level_color(record.level);
        spec.bars[i].level = record.level > 4 ? 4 : record.level;
    }

    static const char *const LEVEL_NAMES[4] = {"Requiere apoyo", "Se acerca al estándar", "Estándar", "Avanzado"};
    spec.legend_count = 4;
    for (uint8_t i = 0; i < 4; ++i) {
        spec.legend[i].color = level_palette(i);
        spec.legend[i].text = LEVEL_NAMES[i];
    }

    return student_chart::build(screen, spec, Handler{forward_event, state});
}

} // namespace banco_ui
