#include "student_dictation_screen.h"

#include <new>

#include "../shared/ui_theme.h"
#include "student_chart_common.h"

namespace banco_ui {
namespace {

using namespace student_chart;

constexpr uint32_t COLOR_ORANGE = 0xF97316;
constexpr uint32_t COLOR_AMBER = 0xF59E0B;

// Same thresholds as the teacher's sheet ("DICTADOS DE ORACIONES"), by grade 1..6, in percent of
// errors over the words of the dictation: RA = red from here, CE = green up to here.
constexpr uint8_t RA_PERCENT[7] = {0, 60, 45, 30, 20, 10, 5};
constexpr uint8_t CE_PERCENT[7] = {0, 40, 30, 20, 10, 5, 0};

// 0 red, 1 amber, 2 green; 3 when the grade or the word count is unknown.
uint8_t error_level(const StudentDictationRecord &record, uint8_t grade)
{
    if (grade < 1 || grade > 6 || record.words == 0) return 3;
    const uint32_t scaled = static_cast<uint32_t>(record.errors) * 100U;
    if (scaled >= RA_PERCENT[grade] * static_cast<uint32_t>(record.words)) return 0;
    if (scaled <= CE_PERCENT[grade] * static_cast<uint32_t>(record.words)) return 2;
    return 1;
}

uint32_t error_color(const StudentDictationRecord &record, uint8_t grade)
{
    if (grade < 1 || grade > 6 || record.words == 0) return COLOR_ORANGE;
    const uint32_t scaled = static_cast<uint32_t>(record.errors) * 100U;
    if (scaled >= RA_PERCENT[grade] * static_cast<uint32_t>(record.words)) return COLOR_RED;
    if (scaled <= CE_PERCENT[grade] * static_cast<uint32_t>(record.words)) return COLOR_GREEN;
    return COLOR_AMBER;
}

struct DictationState {
    StudentDictationActions actions{nullptr, nullptr};
};

void forward_event(Event event, void *context)
{
    auto *state = static_cast<DictationState *>(context);
    if (state == nullptr || state->actions.action == nullptr) return;
    StudentDictationAction action = StudentDictationAction::BACK;
    switch (event) {
    case Event::PREVIOUS_MONTH: action = StudentDictationAction::PREVIOUS_MONTH; break;
    case Event::NEXT_MONTH: action = StudentDictationAction::NEXT_MONTH; break;
    case Event::TIMEOUT: action = StudentDictationAction::TIMEOUT; break;
    default: break;
    }
    state->actions.action(action, state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<DictationState *>(lv_event_get_user_data(event));
    if (state != nullptr) { state->~DictationState(); lv_mem_free(state); }
}

void format_errors(char *out, size_t size, unsigned errors)
{
    lv_snprintf(out, static_cast<uint32_t>(size), errors == 1 ? "%u error" : "%u errores", errors);
}

} // namespace

lv_obj_t *create_student_dictation_screen(lv_obj_t *screen, const StudentDictationInfo &info,
                                          StudentDictationActions actions)
{
    if (screen == nullptr) return nullptr;

    void *memory = lv_mem_alloc(sizeof(DictationState));
    DictationState *state = nullptr;
    if (memory != nullptr) {
        state = new (memory) DictationState();
        state->actions = actions;
        lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);
    }

    Spec spec{};
    spec.title = "Dictado de oraciones";
    spec.month_text = info.month_text;
    spec.empty_text = "Aún no hay dictados este mes";

    const uint8_t total = info.records != nullptr ? info.record_count : 0;
    const uint8_t shown = total > MAX_BARS ? MAX_BARS : total;
    const uint8_t first = static_cast<uint8_t>(total - shown);

    bool has_best = false;
    uint8_t best = 0;
    for (uint8_t i = 0; i < total; ++i) {
        if (!info.records[i].applied) continue;
        if (!has_best || info.records[i].errors < best) {
            best = info.records[i].errors;
            has_best = true;
        }
    }

    spec.summary[0].caption = "ÚLTIMO";
    spec.summary[1].caption = "CALIFICACIÓN";
    spec.summary[2].caption = "MEJOR";
    spec.summary[0].color = COLOR_ORANGE;
    spec.summary[1].color = COLOR_BLUE;
    spec.summary[2].color = COLOR_GREEN;
    lv_snprintf(spec.summary[0].value, sizeof(spec.summary[0].value), "Sin dato");
    lv_snprintf(spec.summary[1].value, sizeof(spec.summary[1].value), "%s",
                info.grade_text != nullptr ? info.grade_text : "Sin dato");
    lv_snprintf(spec.summary[2].value, sizeof(spec.summary[2].value), "Sin dato");
    if (total > 0) {
        const StudentDictationRecord &last = info.records[total - 1];
        if (last.applied)
            format_errors(spec.summary[0].value, sizeof(spec.summary[0].value), last.errors);
    }
    if (has_best) format_errors(spec.summary[2].value, sizeof(spec.summary[2].value), best);

    spec.bar_count = shown;
    const bool graded = info.grade >= 1 && info.grade <= 6;
    if (graded) {
        spec.style = info.sample >= 1 && info.sample <= 5 ? info.sample : 1;
        spec.ra = RA_PERCENT[info.grade];
        spec.ce = CE_PERCENT[info.grade];
    }
    for (uint8_t i = 0; i < shown; ++i) {
        const StudentDictationRecord &record = info.records[first + i];
        spec.bars[i].date = record.date;
        spec.bars[i].color = error_color(record, info.grade);
        spec.bars[i].magnitude = record.errors;
        spec.bars[i].unavailable = !record.applied;
        spec.bars[i].level = error_level(record, info.grade);
        if (record.applied && graded && record.words > 0) {
            const unsigned percent = (record.errors * 100U + record.words / 2U) / record.words;
            spec.bars[i].percent = static_cast<uint8_t>(percent > 255 ? 255 : percent);
            lv_snprintf(spec.bars[i].value, sizeof(spec.bars[i].value), "%u %%", percent);
            lv_snprintf(spec.bars[i].detail, sizeof(spec.bars[i].detail), "%u de %u pal.",
                        static_cast<unsigned>(record.errors), static_cast<unsigned>(record.words));
        } else if (record.applied) {
            lv_snprintf(spec.bars[i].value, sizeof(spec.bars[i].value), "%u",
                        static_cast<unsigned>(record.errors));
        } else {
            lv_snprintf(spec.bars[i].value, sizeof(spec.bars[i].value), "Sin dato");
        }
    }

    char red_text[40], green_text[40];
    if (info.grade >= 1 && info.grade <= 6) {
        lv_snprintf(red_text, sizeof(red_text), "Requiere apoyo (desde %u %%)", static_cast<unsigned>(RA_PERCENT[info.grade]));
        lv_snprintf(green_text, sizeof(green_text), "Est\xC3\xA1ndar (hasta %u %%)", static_cast<unsigned>(CE_PERCENT[info.grade]));
        spec.legend_count = 3;
        spec.legend[0].color = COLOR_RED;   spec.legend[0].text = red_text;
        spec.legend[1].color = COLOR_AMBER; spec.legend[1].text = "Cerca del est\xC3\xA1ndar";
        spec.legend[2].color = COLOR_GREEN; spec.legend[2].text = green_text;
    } else {
        spec.legend_count = 1;
        spec.legend[0].color = COLOR_ORANGE;
        spec.legend[0].text = "Errores por dictado";
    }
    if (spec.legend_count == 1) { // the colored legend already says what is good
        spec.note = "Menos errores es mejor";
        spec.note_color = COLOR_GOLD;
    }

    return student_chart::build(screen, spec, Handler{forward_event, state});
}

} // namespace banco_ui
