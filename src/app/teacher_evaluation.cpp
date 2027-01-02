#include "teacher_evaluation.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>

#include "../services/activity_fields.h"
#include "../services/evaluation_rules.h"
#include "../services/evaluation_store.h"
#include "../services/rubric_ids.h"
#include "../services/rubric_links.h"
#include "../storage/sd_manager.h"
#include "../storage/teacher_activity_store.h"
#include "../ui/teacher/evaluation_model.h"
#include "../ui/teacher/teacher_eval_basic_screens.h"
#include "teacher_host.h"

namespace teacher_evaluation {
namespace {

using namespace banco_ui;

enum class Step : uint8_t { HOME, MAIN, FORM, FIELDS };

struct Store {
    EvalSubject subjects[EVAL_MAX_SUBJECTS];
    EvalRubric rubrics[EVAL_MAX_SUBJECTS][EVAL_TRIMESTERS][EVAL_MAX_RUBRICS];  // rubros por asignatura y trimestre
    uint8_t rubric_count[EVAL_MAX_SUBJECTS][EVAL_TRIMESTERS];
    uint8_t subject_count;
    uint16_t next_id;  // siguiente id de asignatura (nunca se reutiliza)
    uint16_t skipped_ids[EVAL_MAX_SUBJECTS];  // asignaturas cuyo archivo no se pudo leer: se conservan en el indice
    uint8_t skipped_count;
};

Store *s_store = nullptr;  // PSRAM
bool s_loaded = false;     // true: lo que hay en RAM coincide con la microSD y los cambios se guardan
bool s_tried = false;      // ya se intento leer la tarjeta actual
bool s_skip_warned = false;  // ya se aviso (una vez por encendido) de asignaturas ilegibles
Step s_step = Step::HOME;
bool s_form_editing = false;
uint8_t s_subject = 0;
uint8_t s_trimester = 0;  // trimestre que se ve y edita (0..2); no se guarda

void show_note(void *text) { teacher_host::note(static_cast<const char *>(text)); }
// Para avisos que nacen mientras se arma la pantalla: aun no es la activa. `text` debe ser estatico.
void note_later(const char *text) { lv_async_call(show_note, const_cast<char *>(text)); }

// ---- Ids de rubro ----
// El siguiente id tambien se recuerda en NVS: un archivo que llegue sin "sig_r" no hace reutilizar ids.
uint32_t id_mark(uint16_t subject_id)
{
    char key[12];
    snprintf(key, sizeof(key), "s%u", static_cast<unsigned>(subject_id));
    Preferences preferences;
    if (!preferences.begin("banco_rub", true)) return 0;
    const uint32_t mark = preferences.getULong(key, 0);
    preferences.end();
    return mark;
}

void remember_id_mark(uint16_t subject_id, uint32_t next)
{
    if (next <= id_mark(subject_id)) return;
    char key[12];
    snprintf(key, sizeof(key), "s%u", static_cast<unsigned>(subject_id));
    Preferences preferences;
    if (!preferences.begin("banco_rub", false)) return;
    preferences.putULong(key, next);
    preferences.end();
}

uint16_t used_rubric_max(uint16_t subject_id)
{
    uint16_t highest = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const activity_store::Activity *activity = activity_store::slot(slot);
        if (activity != nullptr && activity->subject_id == subject_id && activity->rubric_id > highest)
            highest = activity->rubric_id;
    }
    return highest;
}

// Asigna los ids que falten o esten repetidos. true si hay algo nuevo que guardar.
bool normalize_ids(uint8_t index)
{
    EvalSubject &subject = s_store->subjects[index];
    static_assert(rubric_ids::MAX_COUNT >= EVAL_TRIMESTERS * EVAL_MAX_RUBRICS, "rubric id capacity");
    uint16_t ids[rubric_ids::MAX_COUNT] = {};
    size_t count = 0;
    for (uint8_t t = 0; t < EVAL_TRIMESTERS; ++t)
        for (uint8_t i = 0; i < s_store->rubric_count[index][t]; ++i) ids[count++] = s_store->rubrics[index][t][i].id;
    uint32_t next = subject.rubric_next;
    const uint32_t mark = id_mark(subject.id);
    if (mark > next) next = mark;
    const bool changed = rubric_ids::assign(ids, count, next, used_rubric_max(subject.id));
    count = 0;
    for (uint8_t t = 0; t < EVAL_TRIMESTERS; ++t)
        for (uint8_t i = 0; i < s_store->rubric_count[index][t]; ++i) s_store->rubrics[index][t][i].id = ids[count++];
    const bool moved = next != subject.rubric_next;
    subject.rubric_next = next;
    return changed || moved;
}

bool write_subject(uint8_t index)
{
    if (!sd_manager.isReady()) return false;
    EvalSubject &subject = s_store->subjects[index];
    normalize_ids(index);
    if (!evaluation_store::save_subject(subject, s_store->rubrics[index], s_store->rubric_count[index])) return false;
    subject.rubric_saved = subject.rubric_next;
    remember_id_mark(subject.id, subject.rubric_next);
    return true;
}

// ---- La microSD manda ----
// Olvida lo leido: lo que se muestre despues sale otra vez de la tarjeta.
void drop_card_data()
{
    if (s_store != nullptr) memset(s_store, 0, sizeof(Store));
    s_loaded = false;
    s_tried = false;
}

// Confirma al momento una tarjeta retirada (el sondeo normal puede tardar unos segundos).
void probe_card()
{
    sd_manager.probeCard();
    if (sd_manager.probeSuspect()) sd_manager.probeCard();
}

// Lee la tarjeta una vez por insercion (o al entrar). Nunca escribe sobre archivos que no pudo leer.
void sync_with_card()
{
    if (s_store == nullptr) return;
    if (!sd_manager.isReady()) {
        if (s_loaded || s_tried) drop_card_data();
        return;
    }
    if (s_tried) return;
    probe_card();
    if (!sd_manager.isReady() || !evaluation_store::available()) return;
    if (!activity_store::load()) return;  // los ids nuevos deben superar a los que usan las actividades
    Store *loaded = static_cast<Store *>(heap_caps_calloc(1, sizeof(Store), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (loaded == nullptr) return;
    s_tried = true;
    memset(s_store, 0, sizeof(Store));
    switch (evaluation_store::load(loaded->subjects, loaded->rubrics, loaded->rubric_count, loaded->subject_count,
                                   loaded->next_id, loaded->skipped_ids, &loaded->skipped_count)) {
    case evaluation_store::LoadResult::LOADED:
        if (loaded->subject_count == 0 && loaded->skipped_count != 0) break;  // ninguna legible
        memcpy(s_store, loaded, sizeof(Store));
        s_loaded = true;
        for (uint8_t i = 0; i < s_store->subject_count; ++i) {
            if (!normalize_ids(i))
                s_store->subjects[i].rubric_saved = s_store->subjects[i].rubric_next;
            else if (!write_subject(i))
                note_later("No se pudieron guardar los rubros en la microSD");
        }
        if (s_store->skipped_count > 0 && !s_skip_warned) {
            s_skip_warned = true;
            note_later("Una asignatura no se pudo leer en la microSD. Se conserva sin cambios");
        }
        break;
    case evaluation_store::LoadResult::EMPTY:
        s_store->next_id = 1;
        s_loaded = true;
        break;
    case evaluation_store::LoadResult::UNAVAILABLE: break;
    }
    heap_caps_free(loaded);
}

bool ensure()
{
    if (s_store == nullptr) {
        s_store = static_cast<Store *>(heap_caps_calloc(1, sizeof(Store), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (s_store == nullptr) return false;
    }
    sync_with_card();
    return true;
}

evaluation_rules::View current_view()
{
    const bool memory = ensure();
    return evaluation_rules::view_for(sd_manager.isReady(), memory && s_loaded, memory ? s_store->subject_count : 0,
                                      memory ? s_store->skipped_count : 0);
}

bool persist_subject(uint8_t index)
{
    return s_loaded && index < s_store->subject_count && write_subject(index);
}

bool persist_index()
{
    return s_loaded && evaluation_store::save_index(s_store->subjects, s_store->subject_count, s_store->next_id,
                                                    s_store->skipped_ids, s_store->skipped_count);
}

void announce_saved() { teacher_host::note("Cambios guardados en la microSD"); }

void redraw() { teacher_host::go(teacher_host::View::EVALUATION); }
void go_step(Step step) { s_step = step; redraw(); }

// ---- Cambio que no se pudo guardar ----
// No queda en pantalla como guardado: se vuelve a leer la tarjeta y se redibuja despues de que
// termine el evento actual.
void after_failed_save(void *)
{
    redraw();
    teacher_host::note("No se guard\xC3\xB3");
}

void fail_save()
{
    s_loaded = false;
    s_tried = false;
    lv_async_call(after_failed_save, nullptr);
}

// ---- Id de asignatura ----
uint16_t used_subject_max()
{
    uint16_t highest = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const activity_store::Activity *activity = activity_store::slot(slot);
        if (activity != nullptr && activity->subject_id > highest) highest = activity->subject_id;
    }
    return highest;
}

// Actividades de la asignatura que se esta editando (las viejas sin id, por su nombre). -1: no se pudo contar.
int32_t subject_usage()
{
    if (s_subject >= s_store->subject_count || !s_loaded || !sd_manager.isReady() || !activity_store::load() ||
        activity_store::damaged_count() > 0)
        return -1;
    const EvalSubject &subject = s_store->subjects[s_subject];
    const size_t length = strlen(subject.name);
    int32_t count = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const activity_store::Activity *activity = activity_store::slot(slot);
        if (activity == nullptr) continue;
        if (activity->subject_id == subject.id ||
            (activity->subject_id == 0 && strncmp(activity->name, subject.name, length) == 0 && activity->name[length] == ' '))
            ++count;
    }
    return count;
}

uint16_t subject_rubrics()
{
    uint16_t total = 0;
    for (uint8_t t = 0; s_subject < s_store->subject_count && t < EVAL_TRIMESTERS; ++t)
        total = static_cast<uint16_t>(total + s_store->rubric_count[s_subject][t]);
    return total;
}

void subject_delete_report(bool confirmed, int32_t activities, uint16_t rubrics, void *)
{
    Serial.printf("[Asignatura] borrar: %s id=%u actividades=%ld rubros=%u\n", confirmed ? "confirmado" : "ventana abierta",
                  static_cast<unsigned>(s_subject < s_store->subject_count ? s_store->subjects[s_subject].id : 0),
                  static_cast<long>(activities), static_cast<unsigned>(rubrics));
}

// ---- Formulario ----
void store_fields(EvalSubject &subject, const uint8_t *fields, uint8_t count)
{
    subject.field_count = 0;
    for (uint8_t i = 0; fields != nullptr && i < count && subject.field_count < EVAL_MAX_SUBJECT_FIELDS; ++i)
        if (activity_fields::is_active(fields[i])) subject.fields[subject.field_count++] = fields[i];
}

void form_action(EvalBasicFormAction action, const char *name, uint8_t color, uint8_t icon, const uint8_t *fields,
                 uint8_t field_count, void *)
{
    switch (action) {
    case EvalBasicFormAction::BACK: go_step(Step::MAIN); break;
    case EvalBasicFormAction::TIMEOUT: teacher_host::exit_session(); break;
    case EvalBasicFormAction::SAVE:
        if (name == nullptr) break;
        if (s_form_editing && s_subject < s_store->subject_count) {
            snprintf(s_store->subjects[s_subject].name, sizeof(s_store->subjects[s_subject].name), "%s", name);
            s_store->subjects[s_subject].color = color;
            s_store->subjects[s_subject].icon = icon;
            store_fields(s_store->subjects[s_subject], fields, field_count);
            if (!persist_subject(s_subject)) { s_step = Step::MAIN; fail_save(); break; }
            go_step(Step::MAIN);
            announce_saved();
        } else if (s_store->subject_count < EVAL_MAX_SUBJECTS) {
            // Primero el indice (sin la nueva): asi nunca queda un archivo de asignatura sin indice.
            if (!activity_store::load() || !persist_index()) { s_step = Step::MAIN; fail_save(); break; }
            const uint32_t id = evaluation_rules::next_subject_id(s_store->next_id, id_mark(0), used_subject_max());
            if (id >= 65535U) { teacher_host::note("No quedan n\xC3\xBAmeros de asignatura"); break; }
            EvalSubject &subject = s_store->subjects[s_store->subject_count];
            memset(&subject, 0, sizeof(subject));
            snprintf(subject.name, sizeof(subject.name), "%s", name);
            subject.color = color;
            subject.icon = icon;
            store_fields(subject, fields, field_count);
            memset(s_store->rubrics[s_store->subject_count], 0, sizeof(s_store->rubrics[0]));
            memset(s_store->rubric_count[s_store->subject_count], 0, sizeof(s_store->rubric_count[0]));
            subject.id = static_cast<uint16_t>(id);
            s_store->next_id = static_cast<uint16_t>(id + 1U);
            const uint8_t added = s_store->subject_count++;
            if (!persist_subject(added) || !persist_index()) { s_step = Step::MAIN; fail_save(); break; }
            remember_id_mark(0, id + 1U);  // clave "s0": siguiente id de asignatura
            s_subject = added;
            go_step(Step::MAIN);  // la nueva asignatura queda elegida para agregarle rubros
            announce_saved();
        }
        break;
    case EvalBasicFormAction::DELETE_SUBJECT: {
        if (!s_form_editing || s_subject >= s_store->subject_count) break;
        const int32_t activities = subject_usage();  // se vuelve a contar al confirmar
        if (!evaluation_rules::can_delete_subject(activities)) {
            go_step(Step::MAIN);
            teacher_host::note("No se elimin\xC3\xB3 la asignatura");
            break;
        }
        const uint16_t removed_id = s_store->subjects[s_subject].id;
        for (uint8_t i = s_subject; i + 1 < s_store->subject_count; ++i) {
            s_store->subjects[i] = s_store->subjects[i + 1];
            memcpy(s_store->rubrics[i], s_store->rubrics[i + 1], sizeof(s_store->rubrics[0]));
            memcpy(s_store->rubric_count[i], s_store->rubric_count[i + 1], sizeof(s_store->rubric_count[0]));
        }
        --s_store->subject_count;
        memset(&s_store->subjects[s_store->subject_count], 0, sizeof(EvalSubject));
        memset(s_store->rubrics[s_store->subject_count], 0, sizeof(s_store->rubrics[0]));
        memset(s_store->rubric_count[s_store->subject_count], 0, sizeof(s_store->rubric_count[0]));
        s_step = Step::MAIN;
        if (!persist_index()) { fail_save(); break; }  // primero el indice sin la asignatura; luego su archivo
        evaluation_store::erase_subject(removed_id);
        redraw();
        announce_saved();
        break;
    }
    }
}

// Se renombro o borro un campo formativo: las asignaturas dejan los que ya no existen y se vuelven a guardar
// (en la microSD los campos van por nombre).
void fields_changed(void *)
{
    if (s_store == nullptr) return;
    bool saved = s_loaded;
    for (uint8_t i = 0; i < s_store->subject_count; ++i) {
        EvalSubject &subject = s_store->subjects[i];
        uint8_t kept = 0;
        for (uint8_t j = 0; j < subject.field_count; ++j)
            if (activity_fields::is_active(subject.fields[j])) subject.fields[kept++] = subject.fields[j];
        subject.field_count = kept;
        saved = persist_subject(i) && saved;
    }
    if (saved) announce_saved();
    else fail_save();
}

// ---- Inicio: campos formativos (izquierda) y asignaturas (derecha) ----
void hub_action(EvalHubAction action, void *)
{
    switch (action) {
    case EvalHubAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case EvalHubAction::TIMEOUT: teacher_host::exit_session(); break;
    case EvalHubAction::OPEN_FIELDS: go_step(Step::FIELDS); break;
    case EvalHubAction::OPEN_SUBJECTS: go_step(Step::MAIN); break;
    }
}

void fields_action(EvalFieldsAction action, void *)
{
    switch (action) {
    case EvalFieldsAction::BACK: go_step(Step::HOME); break;
    case EvalFieldsAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

void create_form(lv_obj_t *screen)
{
    const bool editing = s_form_editing && s_subject < s_store->subject_count;
    EvalBasicFormInfo info = {editing, editing ? s_store->subjects[s_subject].name : nullptr,
                              editing ? s_store->subjects[s_subject].color : static_cast<uint8_t>(s_store->subject_count % EVAL_COLOR_COUNT)};
    info.icon = editing ? s_store->subjects[s_subject].icon : static_cast<uint8_t>(0);
    info.fields = activity_fields::names();
    info.field_count = activity_fields::count();
    if (editing) {
        info.selected = s_store->subjects[s_subject].fields;
        info.selected_count = s_store->subjects[s_subject].field_count;
        info.activities = subject_usage();
        info.rubrics = subject_rubrics();
        info.delete_report = subject_delete_report;
    }
    create_teacher_eval_basic_form_screen(screen, info, {form_action, nullptr, fields_changed});
}

// Actividades ligadas a un rubro de la asignatura elegida. -1: no se pudo comprobar (sin microSD, sin
// almacen o con archivos de actividad ilegibles); entonces no se permite borrar.
int32_t rubric_usage(uint16_t rubric_id, void *)
{
    if (s_subject >= s_store->subject_count || !s_loaded || !activity_store::load() ||
        activity_store::damaged_count() > 0)
        return -1;
    int32_t count = 0;
    for (uint16_t slot = 0; slot < activity_store::slot_count(); ++slot) {
        const activity_store::Activity *activity = activity_store::slot(slot);
        if (activity != nullptr && rubric_links::uses(activity->subject_id, activity->rubric_id,
                                                      s_store->subjects[s_subject].id, rubric_id))
            ++count;
    }
    return count;
}

// Registro serie del borrado (sin nombres): distingue si la ventana se abrio y si se confirmo.
void rubric_delete_report(uint16_t rubric_id, int32_t used, bool confirmed, void *)
{
    Serial.printf("[Rubro] borrar: %s id=%u actividades=%ld\n", confirmed ? "confirmado" : "ventana abierta",
                  static_cast<unsigned>(rubric_id), static_cast<long>(used));
}

// ---- Pantalla principal: fichas de asignatura + rubros ----
void main_action(EvalBasicRubricsAction action, EvalRubric *rubrics, uint8_t count, void *)
{
    switch (action) {
    case EvalBasicRubricsAction::BACK: go_step(Step::HOME); break;
    case EvalBasicRubricsAction::TIMEOUT: teacher_host::exit_session(); break;
    case EvalBasicRubricsAction::ADD_SUBJECT:
        if (s_store->subject_count >= EVAL_MAX_SUBJECTS) { teacher_host::note("Ya no caben m\xC3\xA1s asignaturas"); break; }
        s_form_editing = false;
        go_step(Step::FORM);
        break;
    case EvalBasicRubricsAction::CHANGE_VIEW: redraw(); break;
    case EvalBasicRubricsAction::SELECT_TRIMESTER:  // `count` trae el trimestre
        if (count < EVAL_TRIMESTERS) { s_trimester = count; redraw(); }
        break;
    case EvalBasicRubricsAction::EDIT_SUBJECT:
        s_form_editing = true;
        go_step(Step::FORM);
        break;
    case EvalBasicRubricsAction::SELECT_SUBJECT:  // `count` trae el indice de la ficha
        if (count < s_store->subject_count) { s_subject = count; redraw(); }
        break;
    case EvalBasicRubricsAction::CHANGED: {  // se guarda en RAM al aceptar cada cambio (sin redibujar)
        if (rubrics == nullptr || s_subject >= s_store->subject_count || count > EVAL_MAX_RUBRICS) break;
        // Rubro borrado: cuantas actividades lo usaban (antes de sustituir la lista).
        uint16_t kept[EVAL_MAX_RUBRICS] = {};
        for (uint8_t i = 0; i < count; ++i) kept[i] = rubrics[i].id;
        bool removed = false;
        int32_t orphaned = 0;
        for (uint8_t i = 0; i < s_store->rubric_count[s_subject][s_trimester]; ++i) {
            const uint16_t id = s_store->rubrics[s_subject][s_trimester][i].id;
            if (count >= s_store->rubric_count[s_subject][s_trimester] || rubric_links::listed(kept, count, id)) continue;
            removed = true;
            const int32_t used = rubric_usage(id, nullptr);
            if (used > 0) orphaned += used;
        }
        memset(s_store->rubrics[s_subject][s_trimester], 0, sizeof(s_store->rubrics[0][0]));
        memcpy(s_store->rubrics[s_subject][s_trimester], rubrics, sizeof(EvalRubric) * count);
        s_store->rubric_count[s_subject][s_trimester] = count;
        if (!persist_subject(s_subject)) { fail_save(); break; }
        // La pantalla conserva su lista: recibe los ids nuevos para no pedir otros en el siguiente cambio.
        for (uint8_t i = 0; i < count; ++i) rubrics[i].id = s_store->rubrics[s_subject][s_trimester][i].id;
        if (removed) {
            static char message[96];
            if (orphaned == 0)
                snprintf(message, sizeof(message), "Rubro eliminado: ninguna actividad lo usaba");
            else
                snprintf(message, sizeof(message), "Rubro eliminado: %ld %s Sin rubro", static_cast<long>(orphaned),
                         orphaned == 1 ? "actividad qued\xC3\xB3" : "actividades quedaron");
            teacher_host::note(message);
        } else {
            announce_saved();
        }
        break;
    }
    }
}

// ---- Sin tarjeta o archivos ilegibles: solo el aviso y "Regresar" ----
void blocked_action(EvalHubAction action, void *)
{
    if (action == EvalHubAction::TIMEOUT) teacher_host::exit_session();
    else teacher_host::go(teacher_host::View::HOME);
}

// Mientras Evaluacion esta abierta, sigue a la tarjeta: retirada o repuesta se redibuja.
lv_timer_t *s_watch = nullptr;
lv_obj_t *s_watch_screen = nullptr;
evaluation_rules::View s_drawn = evaluation_rules::View::NO_CARD;

void stop_watch()
{
    if (s_watch != nullptr) lv_timer_del(s_watch);
    s_watch = nullptr;
    s_watch_screen = nullptr;
}

void watch_tick(lv_timer_t *)
{
    if (lv_scr_act() != s_watch_screen) { stop_watch(); return; }
    const evaluation_rules::View now = current_view();
    // Pasar de "sin asignaturas" a tenerlas lo hace la propia pantalla al guardar.
    if (evaluation_rules::can_edit(now) == evaluation_rules::can_edit(s_drawn) &&
        (evaluation_rules::can_edit(now) || now == s_drawn))
        return;
    stop_watch();
    s_step = Step::HOME;
    redraw();
}

void watch_deleted(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_DELETE && lv_event_get_target(event) == s_watch_screen) stop_watch();
}

void start_watch(lv_obj_t *screen, evaluation_rules::View view)
{
    stop_watch();
    s_drawn = view;
    s_watch_screen = screen;
    lv_obj_add_event_cb(screen, watch_deleted, LV_EVENT_DELETE, nullptr);
    s_watch = lv_timer_create(watch_tick, 1000, nullptr);
}

void create_main(lv_obj_t *screen)
{
    static EvalBasicItem items[EVAL_MAX_SUBJECTS];
    for (uint8_t i = 0; i < s_store->subject_count; ++i) items[i] = {s_store->subjects[i].name, s_store->subjects[i].color, s_store->subjects[i].icon};
    const bool any = s_store->subject_count > 0;
    EvalBasicRubricsInfo info = {items, s_store->subject_count, s_subject,
                                 any ? s_store->rubrics[s_subject][s_trimester] : nullptr,
                                 any ? s_store->rubric_count[s_subject][s_trimester] : static_cast<uint8_t>(0), s_trimester};
    info.usage = rubric_usage;
    info.delete_report = rubric_delete_report;
    create_teacher_eval_basic_rubrics_screen(screen, info, {main_action, nullptr});
}

}  // namespace

void reset()
{
    s_step = Step::HOME;
    s_form_editing = false;
    s_subject = 0;
    reload();
}

void reload() { s_tried = false; s_loaded = false; }

evaluation_rules::View card_view()
{
    if (sd_manager.isReady()) probe_card();
    return current_view();
}

uint8_t subject_count() { return ensure() ? s_store->subject_count : 0; }

const char *subject_name(uint8_t index)
{
    return ensure() && index < s_store->subject_count ? s_store->subjects[index].name : nullptr;
}

uint8_t subject_color(uint8_t index)
{
    return ensure() && index < s_store->subject_count ? s_store->subjects[index].color : 0;
}

uint16_t subject_id(uint8_t index)
{
    return ensure() && index < s_store->subject_count ? s_store->subjects[index].id : 0;
}

uint8_t rubric_count(uint8_t subject, uint8_t trimester)
{
    if (!ensure() || subject >= s_store->subject_count || trimester < 1 || trimester > EVAL_TRIMESTERS) return 0;
    return s_store->rubric_count[subject][trimester - 1];
}

const char *rubric_name(uint8_t subject, uint8_t trimester, uint8_t rubric)
{
    if (rubric >= rubric_count(subject, trimester)) return nullptr;
    return s_store->rubrics[subject][trimester - 1][rubric].name;
}

bool rubric_position(uint8_t subject, uint16_t id, uint8_t &trimester, uint8_t &position)
{
    if (id == 0 || !ensure() || subject >= s_store->subject_count) return false;
    for (uint8_t t = 0; t < EVAL_TRIMESTERS; ++t)
        for (uint8_t i = 0; i < s_store->rubric_count[subject][t]; ++i)
            if (s_store->rubrics[subject][t][i].id == id) {
                trimester = static_cast<uint8_t>(t + 1);
                position = static_cast<uint8_t>(i + 1);
                return true;
            }
    return false;
}

uint16_t linkable_rubric_id(uint8_t subject, uint8_t trimester, uint8_t position)
{
    if (position == 0 || position > rubric_count(subject, trimester)) return 0;
    const EvalRubric &rubric = s_store->rubrics[subject][trimester - 1][position - 1];
    // Si el id aun no esta en la microSD se intenta guardar ahora.
    if (s_loaded && !rubric_ids::linkable(rubric.id, s_store->subjects[subject].rubric_saved)) write_subject(subject);
    return s_loaded && rubric_ids::linkable(rubric.id, s_store->subjects[subject].rubric_saved) ? rubric.id : 0;
}

uint8_t subject_icon(uint8_t index)
{
    return ensure() && index < s_store->subject_count ? s_store->subjects[index].icon : 0;
}

uint8_t subject_field(uint8_t index)
{
    if (!ensure() || index >= s_store->subject_count || s_store->subjects[index].field_count == 0) return 0;
    return s_store->subjects[index].fields[0];
}

void create(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    if (!ensure()) {
        teacher_host::note("No hay memoria para Evaluaci\xC3\xB3n");
        teacher_host::go(teacher_host::View::HOME);
        return;
    }
    const evaluation_rules::View view = current_view();
    start_watch(screen, view);
    if (!evaluation_rules::can_edit(view)) {
        s_step = Step::HOME;
        create_teacher_eval_blocked_screen(screen, evaluation_rules::view_message(view), {blocked_action, nullptr});
        return;
    }
    if (s_subject >= s_store->subject_count) s_subject = 0;
    if (s_step == Step::FORM && s_form_editing && s_store->subject_count == 0) s_step = Step::MAIN;
    switch (s_step) {
    case Step::HOME: {
        EvalHubInfo info = {activity_fields::active_count(), s_store->subject_count};
        create_teacher_eval_hub_screen(screen, info, {hub_action, nullptr});
        break;
    }
    case Step::FIELDS: create_teacher_eval_fields_screen(screen, {fields_action, nullptr, fields_changed}); break;
    case Step::MAIN: create_main(screen); break;
    case Step::FORM: create_form(screen); break;
    }
}

}  // namespace teacher_evaluation
