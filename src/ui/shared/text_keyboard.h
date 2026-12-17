#pragma once

#include <stddef.h>

#include "lvgl.h"

namespace banco_ui {

struct TextKeyboardConfig {
    const char *initial;       // text already in the field (may be empty)
    size_t max_chars;          // visible characters
    size_t max_bytes;          // UTF-8 bytes without the terminator, up to 63
    bool capitalize_words;     // true for people names; false capitalizes only the first letter
    void (*accept)(const char *text, void *context);  // trimmed, never empty
    void (*cancel)(void *context);                    // may be nullptr
    void *context;
};

// Dimmed window with a Spanish keyboard over `screen`. It deletes itself after accept or
// cancel (both callbacks run before that); deleting `screen` closes it without calling them.
// Returns the overlay, or nullptr if there was no memory.
lv_obj_t *open_text_keyboard(lv_obj_t *screen, const TextKeyboardConfig &config);

} // namespace banco_ui
