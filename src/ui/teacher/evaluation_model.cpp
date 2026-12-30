#include "evaluation_model.h"

#include "../art/art_images.h"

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

namespace {
const char *const KIND_NAMES[EVAL_KIND_COUNT] = {"Sin v\xC3\xADnculo", "Fluidez lectora", "Dictado", "Comprensi\xC3\xB3n lectora",
                                                 "Operaciones b\xC3\xA1sicas", "Tablas de multiplicar"};
const char *const KIND_KEYS[EVAL_KIND_COUNT] = {"", "fluidez", "dictado", "comprension", "operaciones", "tablas"};
}  // namespace

const char *eval_kind_name(uint8_t kind) { return KIND_NAMES[kind < EVAL_KIND_COUNT ? kind : 0]; }
const char *eval_kind_key(uint8_t kind) { return KIND_KEYS[kind < EVAL_KIND_COUNT ? kind : 0]; }

uint8_t eval_kind_from_key(const char *key)
{
    if (key == nullptr || key[0] == '\0') return 0;
    for (uint8_t i = 1; i < EVAL_KIND_COUNT; ++i) {
        const char *a = key;
        const char *b = KIND_KEYS[i];
        while (*a != '\0' && *a == *b) { ++a; ++b; }
        if (*a == '\0' && *b == '\0') return i;
    }
    return 0;
}

namespace {
const struct { const char *key; const lv_img_dsc_t *image; } ICONS[EVAL_ICON_COUNT] = {
    {"libro", &art::asig_01_libro},          {"lapiz", &art::asig_02_lapiz},
    {"calculadora", &art::asig_03_calculadora}, {"matraz", &art::asig_04_matraz},
    {"globo", &art::asig_05_globo},          {"reloj_arena", &art::asig_06_reloj_arena},
    {"balanza", &art::asig_07_balanza},      {"balon", &art::asig_08_balon},
    {"paleta", &art::asig_09_paleta},        {"nota_musical", &art::asig_10_nota_musical},
    {"dialogo", &art::asig_11_dialogo},      {"engranaje", &art::asig_12_engranaje},
    {"corazon", &art::asig_13_corazon},      {"bombilla", &art::asig_14_bombilla},
    {"estrella", &art::asig_15_estrella},    {"hoja", &art::asig_16_hoja},
};
}  // namespace

const lv_img_dsc_t *eval_icon_image(uint8_t icon) { return icon >= 1 && icon <= EVAL_ICON_COUNT ? ICONS[icon - 1].image : nullptr; }
const char *eval_icon_key(uint8_t icon) { return icon >= 1 && icon <= EVAL_ICON_COUNT ? ICONS[icon - 1].key : ""; }

uint8_t eval_icon_from_key(const char *key)
{
    if (key == nullptr || key[0] == '\0') return 0;
    for (uint8_t i = 0; i < EVAL_ICON_COUNT; ++i) {
        const char *a = key;
        const char *b = ICONS[i].key;
        while (*a != '\0' && *a == *b) { ++a; ++b; }
        if (*a == '\0' && *b == '\0') return static_cast<uint8_t>(i + 1);
    }
    return 0;
}

const EvalColor &eval_color(uint8_t index) { return COLORS[index < EVAL_COLOR_COUNT ? index : 0]; }

}  // namespace banco_ui
