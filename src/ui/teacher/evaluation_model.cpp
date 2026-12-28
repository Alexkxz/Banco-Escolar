#include "evaluation_model.h"

namespace banco_ui {

namespace {
const EvalColor COLORS[EVAL_COLOR_COUNT] = {
    {"Rojo", 0xDC2626, 0xFFFFFF},
    {"Azul", 0x2563EB, 0xFFFFFF},
    {"Verde", 0x15803D, 0xFFFFFF},
    {"Amarillo", 0xFACC15, 0x1F2937},
    {"Morado", 0x7C3AED, 0xFFFFFF},
    {"Turquesa", 0x0E7490, 0xFFFFFF},
    {"Rosa", 0xDB2777, 0xFFFFFF},
    {"Gris", 0x475569, 0xFFFFFF},
};
}  // namespace

const EvalColor &eval_color(uint8_t index) { return COLORS[index < EVAL_COLOR_COUNT ? index : 0]; }

}  // namespace banco_ui
