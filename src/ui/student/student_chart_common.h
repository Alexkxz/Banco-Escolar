#pragma once

// Shared layout for the "Fluidez lectora" and "Dictado de oraciones" screens: month selector,
// three summary cards, a bar chart (up to 6 bars) with legend, Regresar and the idle guard.
// Internal helper: use student_fluency_screen.h / student_dictation_screen.h instead.

#include "lvgl.h"

namespace banco_ui {
namespace student_chart {

constexpr uint8_t MAX_BARS = 6;
constexpr uint8_t MAX_LEGEND = 4;

enum class Event : uint8_t { BACK, PREVIOUS_MONTH, NEXT_MONTH, TIMEOUT };

struct Handler {
    void (*on_event)(Event event, void *context);
    void *context;
};

struct Bar {
    char value[12];        // text above the bar, for example "85" or "N/A"
    const char *date;     // short date below the bar, for example "12 nov"
    uint16_t magnitude;   // drives the bar height (relative to the largest)
    uint32_t color;
    bool unavailable;     // draws a short grey stub
    // Only for graded charts (Spec::style != 0), e.g. dictation:
    uint8_t level;        // 0 = requiere apoyo (red), 1 = se acerca (amber), 2 = estándar (green), 3 = avanzado (blue)
    uint8_t percent;      // error percentage (informational)
    char detail[20];      // small text, for example "5 de 12 pal."
};

struct Summary {
    const char *caption;  // for example "ÚLTIMA"
    char value[28];
    uint32_t color;
};

struct LegendItem {
    uint32_t color;
    const char *text;
};

struct Spec {
    const char *title;
    const char *month_text;
    Summary summary[3];
    Bar bars[MAX_BARS];
    uint8_t bar_count;
    LegendItem legend[MAX_LEGEND];
    uint8_t legend_count;
    const char *note;      // optional text at the top right of the chart
    uint32_t note_color;
    const char *empty_text;
    // Graded chart (dictation): bars with a level symbol, percentage and detail. 0 = classic bars.
    uint8_t style;         // 1..5 dictation samples (1 symbols); 11 goals, 12 line, 13 rows, 14 cards, 15 rings = fluency samples
    uint16_t cut_near;     // fluency: PPM where "cerca del estándar" starts (0 = unknown)
    uint16_t cut_standard; // fluency: PPM where "estándar" starts (0 = unknown)
    uint16_t cut_advanced; // fluency: PPM where "avanzado" starts (0 = unknown)
    uint8_t ra;            // dictation: error % from which the bar is red
    uint8_t ce;            // dictation: error % up to which the bar is green
};

// Text is copied into labels while building; `spec` may live on the caller's stack.
lv_obj_t *build(lv_obj_t *screen, const Spec &spec, Handler handler);

} // namespace student_chart
} // namespace banco_ui
