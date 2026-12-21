#include "user_login_screen.h"
#include "../art/art_images.h"

#include <string.h>
#include <new>

#include "../shared/ui_theme.h"

namespace banco_ui {
namespace {

constexpr uint8_t PASSWORD_LENGTH = 8;
constexpr uint8_t MAX_ATTEMPTS = 3;
constexpr uint32_t LOCK_SECONDS = 30;

constexpr lv_coord_t TILE_WIDTH = 176;
constexpr lv_coord_t TILE_HEIGHT = 132;
constexpr lv_coord_t DOT_SIZE = 26;

struct Tone { ThemeColor pale; ThemeColor vivid; };
constexpr Tone TONES[] = {
    {COLOR_BLUE_PALE, COLOR_BLUE}, {COLOR_GREEN_PALE, COLOR_GREEN},
    {COLOR_GOLD_PALE, COLOR_GOLD}, {COLOR_RED_PALE, COLOR_RED},
};

struct LoginState {
    const LoginUser *users = nullptr;
    size_t count = 0;
    UserLoginActions actions;
    uint8_t page = 0;
    size_t selected = 0;
    char digits[PASSWORD_LENGTH + 1] = {};
    uint8_t length = 0;
    uint32_t lock_remaining = 0;
    bool creating = false;                 // choosing a new password
    bool confirming = false;               // second time
    char first[PASSWORD_LENGTH + 1] = {};

    lv_obj_t *title = nullptr;
    lv_obj_t *leave_label = nullptr;
    lv_obj_t *subtitle = nullptr;
    lv_obj_t *picker = nullptr;
    lv_obj_t *entry = nullptr;
    lv_obj_t *tiles = nullptr;       // container rebuilt on each page change
    lv_obj_t *page_prev = nullptr;
    lv_obj_t *page_next = nullptr;
    lv_obj_t *page_dots = nullptr;
    lv_obj_t *pager = nullptr;
    lv_obj_t *entry_avatar = nullptr; // container rebuilt on each selection
    lv_obj_t *entry_name = nullptr;
    lv_obj_t *dots[PASSWORD_LENGTH] = {};
    lv_obj_t *message = nullptr;
    lv_obj_t *keys = nullptr;
    lv_timer_t *timer = nullptr;
};

// Kept outside the screen so that leaving it does not reset them.
uint32_t s_gesture_ms = 0;
uint8_t s_failures = 0;
bool s_locked = false;
uint32_t s_lock_started = 0;

uint32_t lock_seconds_left()
{
    if (!s_locked) return 0;
    const uint32_t elapsed = lv_tick_elaps(s_lock_started);
    if (elapsed >= LOCK_SECONDS * 1000U) { s_locked = false; s_failures = 0; return 0; }
    return (LOCK_SECONDS * 1000U - elapsed + 999U) / 1000U;
}

struct KeyContext { LoginState *state; char key; };
struct TileContext { LoginState *state; size_t index; };

constexpr uint8_t TILES_PER_PAGE = 4;  // una fila de 4 alumnos por pagina

uint8_t page_count(const LoginState *state)
{
    return static_cast<uint8_t>((state->count + TILES_PER_PAGE - 1) / TILES_PER_PAGE);
}

// First character of up to two words, UTF-8 aware, ASCII letters upper-cased.
void make_initials(const char *name, char *out, size_t size)
{
    out[0] = '\0';
    if (name == nullptr || size < 9) return;
    size_t used = 0;
    bool word_start = true;
    uint8_t words = 0;
    for (const char *p = name; *p != '\0' && words < 2;) {
        const uint8_t lead = static_cast<uint8_t>(*p);
        const size_t len = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        if (lead == ' ') { word_start = true; ++p; continue; }
        if (word_start && used + len < size) {
            for (size_t i = 0; i < len && p[i] != '\0'; ++i) out[used++] = p[i];
            if (len == 1 && out[used - 1] >= 'a' && out[used - 1] <= 'z') out[used - 1] -= 32;
            out[used] = '\0';
            ++words;
            word_start = false;
        }
        p += len;
    }
}

lv_obj_t *make_avatar(lv_obj_t *parent, const LoginUser &user, size_t index, lv_coord_t size)
{
    const Tone &tone = TONES[index % (sizeof(TONES) / sizeof(TONES[0]))];
    lv_obj_t *avatar = lv_obj_create(parent);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, size, size);
    lv_obj_set_style_radius(avatar, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(avatar, lv_color_hex(tone.pale), 0);
    lv_obj_set_style_bg_opa(avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(avatar, lv_color_hex(tone.vivid), 0);
    lv_obj_set_style_border_width(avatar, 3, 0);
    lv_obj_clear_flag(avatar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    if (user.avatar != nullptr) {
        // Square photo slightly larger than the circle: the mask trims it and the ring goes on top.
        lv_obj_set_style_clip_corner(avatar, true, 0);
        lv_obj_set_style_border_post(avatar, true, 0);
        lv_obj_t *image = lv_img_create(avatar);
        lv_img_set_src(image, user.avatar);
        if (user.avatar->header.w > 0)
            lv_img_set_zoom(image, static_cast<uint16_t>(256 * (size + 2) / user.avatar->header.w));
        lv_obj_center(image);
        lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    } else if (index != 0) { // students without their own picture: the generic art avatar
        lv_obj_t *image = lv_img_create(avatar);
        lv_img_set_src(image, &art::avatar_alumno_128);
        lv_img_set_zoom(image, static_cast<uint16_t>(256 * (size - 6) / 128));
        lv_obj_center(image);
        lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    } else { // index 0 is the teacher
        lv_obj_t *image = lv_img_create(avatar);
        lv_img_set_src(image, &art::avatar_maestro_128);
        lv_img_set_zoom(image, static_cast<uint16_t>(256 * (size - 6) / 128));
        lv_obj_center(image);
        lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    }
    return avatar;
}

void style_solid(lv_obj_t *button, uint32_t color, uint32_t pressed)
{
    make_button_solid(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(pressed), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
}

// ---- password view ----

void paint_dots(LoginState *state, uint32_t filled_color)
{
    for (uint8_t i = 0; i < PASSWORD_LENGTH; ++i)
        lv_obj_set_style_bg_color(state->dots[i],
            lv_color_hex(i < state->length ? filled_color : COLOR_BORDER), 0);
}

void set_keys_enabled(LoginState *state, bool enabled)
{
    const uint32_t count = lv_obj_get_child_cnt(state->keys);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *key = lv_obj_get_child(state->keys, i);
        if (enabled) lv_obj_clear_state(key, LV_STATE_DISABLED);
        else lv_obj_add_state(key, LV_STATE_DISABLED);
    }
}

void clear_entry(LoginState *state)
{
    memset(state->digits, 0, sizeof(state->digits));
    state->length = 0;
    paint_dots(state, COLOR_GOLD);
}

void set_message(LoginState *state, const char *text, uint32_t color)
{
    lv_label_set_text(state->message, text);
    lv_obj_set_style_text_color(state->message, lv_color_hex(color), 0);
}

void show_lock_message(LoginState *state)
{
    char text[64];
    lv_snprintf(text, sizeof(text), "Demasiados intentos. Espera %u s",
                static_cast<unsigned>(state->lock_remaining));
    set_message(state, text, COLOR_RED);
}

void lock_tick(lv_timer_t *timer)
{
    auto *state = static_cast<LoginState *>(timer->user_data);
    if (state == nullptr) return;
    state->lock_remaining = lock_seconds_left();
    if (state->lock_remaining == 0) {
        lv_timer_pause(timer);
        set_keys_enabled(state, true);
        set_message(state, "Ya puedes intentar de nuevo", COLOR_MUTED);
        return;
    }
    show_lock_message(state);
}

void submit(LoginState *state)
{
    const LoginUser &user = state->users[state->selected];
    char password[PASSWORD_LENGTH + 1];
    memcpy(password, state->digits, sizeof(password));
    if (state->creating) {
        if (!state->confirming) {
            memcpy(state->first, password, sizeof(state->first));
            memset(password, 0, sizeof(password));
            state->confirming = true;
            clear_entry(state);
            set_message(state, "Escr\xC3\xAD" "bela otra vez", COLOR_MUTED);
            return;
        }
        const bool same = memcmp(state->first, password, sizeof(password)) == 0;
        const bool saved = same && state->actions.create_password(user.user_id, password,
                                                                  state->actions.context);
        memset(password, 0, sizeof(password));
        memset(state->first, 0, sizeof(state->first));
        state->confirming = false;
        clear_entry(state);
        if (!saved) {
            set_message(state, same ? "No se pudo guardar. Intenta de nuevo"
                                    : "No coinciden. Empieza de nuevo", COLOR_RED);
            return;
        }
        set_message(state, "Clave guardada", COLOR_GREEN);
        if (state->actions.accepted != nullptr)
            state->actions.accepted(user.user_id, state->actions.context);
        return;
    }
    const bool ok = state->actions.verify != nullptr &&
                    state->actions.verify(user.user_id, password, state->actions.context);
    memset(password, 0, sizeof(password));
    if (ok) {
        s_failures = 0;
        memset(state->digits, 0, sizeof(state->digits));
        state->length = 0;
        paint_dots(state, COLOR_GREEN);
        set_message(state, state->actions.demo
            ? "Clave correcta (demo) \xC2\xB7 no se inicia sesi\xC3\xB3n" : "Clave correcta", COLOR_GREEN);
        // Last use of `state`: accepted() may replace the screen.
        if (state->actions.accepted != nullptr)
            state->actions.accepted(user.user_id, state->actions.context);
        return;
    }
    ++s_failures;
    paint_dots(state, COLOR_RED);
    memset(state->digits, 0, sizeof(state->digits));
    state->length = 0;
    if (s_failures >= MAX_ATTEMPTS) {
        s_locked = true;
        s_lock_started = lv_tick_get();
        state->lock_remaining = LOCK_SECONDS;
        set_keys_enabled(state, false);
        show_lock_message(state);
        lv_timer_reset(state->timer);
        lv_timer_resume(state->timer);
        if (state->actions.locked != nullptr)
            state->actions.locked(user.user_id, state->actions.context);
    } else {
        char text[48];
        const unsigned left = MAX_ATTEMPTS - s_failures;
        lv_snprintf(text, sizeof(text), "Clave incorrecta. Te quedan %u intento%s", left,
                    left == 1 ? "" : "s");
        set_message(state, text, COLOR_RED);
    }
}

void key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *key = static_cast<KeyContext *>(lv_event_get_user_data(event));
    if (key == nullptr || key->state == nullptr || key->state->lock_remaining > 0) return;
    LoginState *state = key->state;
    if (key->key == '<') {
        if (state->length > 0) state->digits[--state->length] = '\0';
        paint_dots(state, COLOR_GOLD);
        return;
    }
    if (key->key == 'C') {
        clear_entry(state);
        set_message(state, "", COLOR_MUTED);
        return;
    }
    if (key->key >= '0' && key->key <= '9' && state->length < PASSWORD_LENGTH) {
        if (state->length == 0) set_message(state, "", COLOR_MUTED);
        state->digits[state->length++] = key->key;
        state->digits[state->length] = '\0';
        paint_dots(state, COLOR_GOLD);
        if (state->length == PASSWORD_LENGTH) submit(state);
    }
}

void free_key_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *key = static_cast<KeyContext *>(lv_event_get_user_data(event));
    if (key != nullptr) lv_mem_free(key);
}

void add_key(LoginState *state, const char *label, char key, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *button = create_button(state->keys, label, false);
    lv_obj_set_size(button, 138, 52);
    lv_obj_set_pos(button, x, y);
    if (key == '<') style_solid(button, COLOR_RED_PALE, COLOR_RED);
    else style_solid(button, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text != nullptr && key >= '0' && key <= '9') lv_obj_set_style_text_font(text, ui_title_font(), 0);
    void *memory = lv_mem_alloc(sizeof(KeyContext));
    if (memory == nullptr) return;
    auto *context = new (memory) KeyContext{state, key};
    lv_obj_add_event_cb(button, key_event, LV_EVENT_CLICKED, context);
    lv_obj_add_event_cb(button, free_key_event, LV_EVENT_DELETE, context);
}

// ---- views ----

void show_picker(LoginState *state);

void fill_tiles(LoginState *state);

void tile_event(lv_event_t *event);

void show_entry(LoginState *state, size_t index)
{
    state->selected = index;
    const LoginUser &user = state->users[index];
    lv_obj_add_flag(state->picker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->pager, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(state->entry, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(state->title, "Escribe tu clave");
    lv_label_set_text(state->subtitle, "8 n\xC3\xBAmeros");
    lv_label_set_text(state->leave_label, "Regresar");
    if (state->entry_avatar != nullptr) lv_obj_del(state->entry_avatar);
    state->entry_avatar = make_avatar(state->entry, user, index, 132);
    lv_obj_set_pos(state->entry_avatar, 102, 0);
    lv_label_set_text(state->entry_name, user.display_name != nullptr ? user.display_name : "");
    lv_obj_set_style_text_font(state->entry_name, ui_title_font(), 0);
    set_name_label(state->entry_name, user.display_name, 280, 64);
    clear_entry(state);
    state->confirming = false;
    memset(state->first, 0, sizeof(state->first));
    state->creating = state->actions.create_password != nullptr &&
        (state->actions.replace_password || state->actions.has_password == nullptr ||
         !state->actions.has_password(user.user_id, state->actions.context));
    if (state->creating) {
        lv_label_set_text(state->title, "Crea tu clave");
        lv_label_set_text(state->subtitle, "8 n\xC3\xBAmeros \xC2\xB7 la escribir\xC3\xA1s dos veces");
    }
    // An active lock must survive going back and choosing a user again.
    state->lock_remaining = lock_seconds_left();
    if (state->lock_remaining == 0) {
        if (state->timer != nullptr) lv_timer_pause(state->timer);
        set_message(state, "", COLOR_MUTED);
    } else {
        show_lock_message(state);
        if (state->timer != nullptr) lv_timer_resume(state->timer);
    }
    set_keys_enabled(state, state->lock_remaining == 0);
}

void show_picker(LoginState *state)
{
    lv_obj_clear_flag(state->picker, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(state->pager, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(state->entry, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(state->title, "\xC2\xBF" "Qui\xC3\xA9n eres?");
    lv_label_set_text(state->subtitle, state->actions.picker_note != nullptr
                                           ? state->actions.picker_note : "Toca tu nombre");
    lv_label_set_text(state->leave_label, "Regresar");
    clear_entry(state);
}

void tile_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *tile = static_cast<TileContext *>(lv_event_get_user_data(event));
    if (tile == nullptr || tile->state == nullptr) return;
    if (lv_tick_elaps(s_gesture_ms) < 450) return;  // el dedo acaba de deslizar: no es un toque
    LoginState *state = tile->state;
    const uint32_t user_id = state->users[tile->index].user_id;
    if (state->actions.needs_password != nullptr &&
        !state->actions.needs_password(user_id, state->actions.context)) {
        // Last use of `state`: accepted() may replace the screen.
        if (state->actions.accepted != nullptr) state->actions.accepted(user_id, state->actions.context);
        return;
    }
    show_entry(state, tile->index);
}

void free_tile_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *tile = static_cast<TileContext *>(lv_event_get_user_data(event));
    if (tile != nullptr) lv_mem_free(tile);
}

void refresh_pager(LoginState *state)
{
    const uint8_t pages = page_count(state);
    if (state->page_prev != nullptr) {
        if (state->page == 0) lv_obj_add_state(state->page_prev, LV_STATE_DISABLED);
        else lv_obj_clear_state(state->page_prev, LV_STATE_DISABLED);
    }
    if (state->page_next != nullptr) {
        if (state->page + 1 >= pages) lv_obj_add_state(state->page_next, LV_STATE_DISABLED);
        else lv_obj_clear_state(state->page_next, LV_STATE_DISABLED);
    }
    if (state->page_dots != nullptr) {
        lv_label_set_text_fmt(state->page_dots, "%u / %u", static_cast<unsigned>(state->page + 1),
                              static_cast<unsigned>(pages));
    }
}

lv_obj_t *build_tile(LoginState *state, lv_obj_t *parent, size_t index, lv_coord_t w, lv_coord_t h)
{
    const bool teacher = index == 0;
    lv_obj_t *tile = create_panel(parent, w, h);
    lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_set_style_radius(tile, 20, 0);
    lv_obj_set_style_border_width(tile, 2, 0);
    lv_obj_set_style_border_color(tile, lv_color_hex(teacher ? COLOR_GOLD : COLOR_BORDER), 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(COLOR_BLUE_PALE), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    void *memory = lv_mem_alloc(sizeof(TileContext));
    if (memory != nullptr) {
        auto *context = new (memory) TileContext{state, index};
        lv_obj_add_event_cb(tile, tile_event, LV_EVENT_CLICKED, context);
        lv_obj_add_event_cb(tile, free_tile_event, LV_EVENT_DELETE, context);
    }
    return tile;
}

// Nombre (y "Maestro" si el nombre no lo dice ya) bajo o junto a la foto.
void add_tile_name(lv_obj_t *tile, const LoginUser &user, size_t index, lv_coord_t x, lv_coord_t y,
                   lv_coord_t width, lv_coord_t max_height, lv_align_t align, lv_text_align_t text_align)
{
    const bool shows_role = index == 0 && user.display_name != nullptr &&
                            strcmp(user.display_name, "Maestro") != 0;
    lv_obj_t *name = create_label(tile, user.display_name, COLOR_TEXT);
    lv_obj_set_style_text_align(name, text_align, 0);
    set_name_label(name, user.display_name, width, shows_role ? 22 : max_height);
    lv_obj_align(name, align, x, y);
    if (shows_role) {
        lv_obj_t *role = create_label(tile, "Maestro", COLOR_GOLD);
        set_single_line_label(role, width);
        lv_obj_set_style_text_align(role, text_align, 0);
        lv_obj_align(role, align, x, y + 22);
    }
}

void fill_tiles(LoginState *state)
{
    if (state->tiles != nullptr) lv_obj_del(state->tiles);
    state->tiles = lv_obj_create(state->picker);
    lv_obj_remove_style_all(state->tiles);
    lv_obj_set_size(state->tiles, 800, 286);
    lv_obj_set_pos(state->tiles, 0, 0);
    lv_obj_clear_flag(state->tiles, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    const size_t first = static_cast<size_t>(state->page) * TILES_PER_PAGE;
    for (uint8_t slot = 0; slot < TILES_PER_PAGE && first + slot < state->count; ++slot) {
        const size_t index = first + slot;
        const LoginUser &user = state->users[index];
        // Una sola fila de 4 por pagina, fotos grandes.
        lv_obj_t *tile = build_tile(state, state->tiles, index, 176, 252);
        lv_obj_set_pos(tile, 24 + slot * 192, 17);
        lv_obj_t *avatar = make_avatar(tile, user, index, 132);
        lv_obj_align(avatar, LV_ALIGN_TOP_MID, 0, 14);
        add_tile_name(tile, user, index, 0, 156, 160, 66, LV_ALIGN_TOP_MID, LV_TEXT_ALIGN_CENTER);
    }
    refresh_pager(state);
}

void page_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<LoginState *>(lv_obj_get_user_data(
        static_cast<lv_obj_t *>(lv_event_get_target(event))));
    const intptr_t delta = reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    const intptr_t target = static_cast<intptr_t>(state->page) + delta;
    if (target < 0 || target >= page_count(state)) return;
    state->page = static_cast<uint8_t>(target);
    fill_tiles(state);
}

void gesture_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_GESTURE) return;
    auto *state = static_cast<LoginState *>(lv_event_get_user_data(event));
    if (state == nullptr || lv_obj_has_flag(state->picker, LV_OBJ_FLAG_HIDDEN)) return;
    const lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    s_gesture_ms = lv_tick_get();
    intptr_t target = state->page;
    if (dir == LV_DIR_LEFT) target += 1;        // el dedo va a la izquierda: siguiente pagina
    else if (dir == LV_DIR_RIGHT) target -= 1;
    else return;
    if (target < 0 || target >= page_count(state)) return;
    state->page = static_cast<uint8_t>(target);
    fill_tiles(state);
}

void leave_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    auto *state = static_cast<LoginState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (!state->actions.replace_password && state->actions.open_user_id == 0xFFFFFFFFu &&
        !lv_obj_has_flag(state->entry, LV_OBJ_FLAG_HIDDEN)) {
        show_picker(state);
        return;
    }
    if (state->actions.back != nullptr) state->actions.back(state->actions.context);
}

void free_state_event(lv_event_t *event)
{
    if (event == nullptr || lv_event_get_code(event) != LV_EVENT_DELETE) return;
    auto *state = static_cast<LoginState *>(lv_event_get_user_data(event));
    if (state == nullptr) return;
    if (state->timer != nullptr) lv_timer_del(state->timer);
    memset(state->digits, 0, sizeof(state->digits));
    memset(state->first, 0, sizeof(state->first));
    state->~LoginState();
    lv_mem_free(state);
}

lv_obj_t *add_pager_button(LoginState *state, lv_obj_t *parent, const char *symbol,
                           lv_coord_t x, intptr_t delta)
{
    lv_obj_t *button = create_button(parent, "");
    style_solid(button, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_size(button, 64, 44);
    lv_obj_set_pos(button, x, 0);
    lv_obj_t *label = create_label(button, symbol, COLOR_TEXT);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_26, 0);
    lv_obj_center(label);
    lv_obj_set_user_data(button, state);
    lv_obj_add_event_cb(button, page_event, LV_EVENT_CLICKED, reinterpret_cast<void *>(delta));
    return button;
}

} // namespace

lv_obj_t *create_user_login_screen(lv_obj_t *screen, const LoginUser *users, size_t user_count,
                                   UserLoginActions actions)
{
    if (screen == nullptr) return nullptr;
    style_screen(screen);
    void *memory = lv_mem_alloc(sizeof(LoginState));
    if (memory == nullptr || users == nullptr || user_count == 0) return screen;
    auto *state = new (memory) LoginState();
    state->users = users;
    state->count = user_count;
    state->actions = actions;
    lv_obj_add_event_cb(screen, free_state_event, LV_EVENT_DELETE, state);

    state->title = create_label(screen, "", COLOR_NAVY);
    lv_obj_set_style_text_font(state->title, ui_title_font(), 0);
    set_single_line_label(state->title, 744);
    lv_obj_align(state->title, LV_ALIGN_TOP_LEFT, 28, 52);
    state->subtitle = create_label(screen, "", COLOR_MUTED);
    set_single_line_label(state->subtitle, 744);
    lv_obj_align(state->subtitle, LV_ALIGN_TOP_LEFT, 30, 84);

    // Back/leave button: exits the picker, or returns from the password view to the picker.
    lv_obj_t *leave = create_button(screen, "Regresar");
    style_solid(leave, COLOR_BUTTON_SECONDARY, COLOR_BUTTON_PRESSED);
    lv_obj_set_size(leave, 160, 44);
    lv_obj_set_pos(leave, 24, 400);
    state->leave_label = lv_obj_get_child(leave, 0);
    lv_obj_add_event_cb(leave, leave_event, LV_EVENT_CLICKED, state);

    lv_obj_add_event_cb(screen, gesture_event, LV_EVENT_GESTURE, state);

    // Picker view
    state->picker = lv_obj_create(screen);
    lv_obj_remove_style_all(state->picker);
    lv_obj_set_size(state->picker, 800, 292);
    lv_obj_set_pos(state->picker, 0, 108);
    // Not clickable: it must not swallow the touches meant for Regresar and the pager below it.
    lv_obj_clear_flag(state->picker, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_t *pager = lv_obj_create(screen);
    state->pager = pager;
    lv_obj_remove_style_all(pager);
    lv_obj_set_size(pager, 300, 44);
    lv_obj_set_pos(pager, 476, 400);
    lv_obj_clear_flag(pager, LV_OBJ_FLAG_SCROLLABLE);
    state->page_prev = add_pager_button(state, pager, LV_SYMBOL_LEFT, 0, -1);
    style_pager_button(state->page_prev);
    state->page_next = add_pager_button(state, pager, LV_SYMBOL_RIGHT, 236, 1);
    style_pager_button(state->page_next);
    state->page_dots = create_label(pager, "", COLOR_MUTED);
    lv_obj_set_width(state->page_dots, 100);
    lv_obj_set_style_text_align(state->page_dots, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(state->page_dots, LV_ALIGN_TOP_MID, 0, 12);

    // Password view
    state->entry = lv_obj_create(screen);
    lv_obj_remove_style_all(state->entry);
    lv_obj_set_size(state->entry, 800, 290);
    lv_obj_set_pos(state->entry, 0, 108);
    lv_obj_clear_flag(state->entry, LV_OBJ_FLAG_SCROLLABLE);
    state->entry_name = create_label(state->entry, "", COLOR_NAVY);
    lv_obj_set_style_text_font(state->entry_name, ui_title_font(), 0);
    set_single_line_label(state->entry_name, 280);
    lv_obj_set_style_text_align(state->entry_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->entry_name, 24, 142);
    for (uint8_t i = 0; i < PASSWORD_LENGTH; ++i) {
        lv_obj_t *dot = lv_obj_create(state->entry);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
        lv_obj_set_pos(dot, 400 + i * (DOT_SIZE + 14), 4);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        state->dots[i] = dot;
    }
    state->message = create_label(state->entry, "", COLOR_MUTED);
    lv_obj_set_width(state->message, 446);
    lv_obj_set_style_text_align(state->message, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(state->message, 330, 40);
    state->keys = lv_obj_create(state->entry);
    lv_obj_remove_style_all(state->keys);
    lv_obj_set_size(state->keys, 434, 226);
    lv_obj_set_pos(state->keys, 336, 64);
    lv_obj_clear_flag(state->keys, LV_OBJ_FLAG_SCROLLABLE);
    const char *labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Borrar", "0", "Limpiar"};
    const char keys[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '<', '0', 'C'};
    for (uint8_t i = 0; i < 12; ++i)
        add_key(state, labels[i], keys[i], (i % 3) * 148, (i / 3) * 58);

    state->timer = lv_timer_create(lock_tick, 1000, state);
    lv_timer_pause(state->timer);

    lv_obj_add_flag(state->entry, LV_OBJ_FLAG_HIDDEN);
    fill_tiles(state);
    show_picker(state);
    if (actions.replace_password) show_entry(state, 0);
    else if (actions.open_user_id != 0xFFFFFFFFu) {
        for (size_t i = 0; i < state->count; ++i)
            if (state->users[i].user_id == actions.open_user_id) { show_entry(state, i); break; }
    }
    return screen;
}

} // namespace banco_ui
