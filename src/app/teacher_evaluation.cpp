#include "teacher_evaluation.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>

#include "../services/activity_fields.h"
#include "../services/evaluation_store.h"
#include "../services/rubric_ids.h"
#include "../services/rubric_links.h"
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
bool s_dirty = false;      // cambios hechos sin microSD: se guardan cuando la tarjeta este vacia (ver sync_with_card)
bool s_unsaved = false;    // en esta accion hubo un cambio que no se pudo guardar por falta de microSD
bool s_skip_warned = false;  // ya se aviso (una vez por encendido) de asignaturas ilegibles
bool s_wrote = false;      // se guardo algo en esta accion
bool s_failed = false;     // algo no se pudo guardar en esta accion
Step s_step = Step::HOME;
bool s_form_editing = false;
uint8_t s_subject = 0;
uint8_t s_trimester = 0;  // trimestre que se ve y edita (0..2); no se guarda

void persist_subject(uint8_t index);
void persist_index();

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
    EvalSubject &subject = s_store->subjects[index];
    normalize_ids(index);
    if (!evaluation_store::save_subject(subject, s_store->rubrics[index], s_store->rubric_count[index])) return false;
    subject.rubric_saved = subject.rubric_next;
    remember_id_mark(subject.id, subject.rubric_next);
    return true;
}

// Escribe todo lo que hay en RAM en una microSD vacia. false si algo no se pudo escribir.
bool flush_all()
{
    for (uint8_t i = 0; i < s_store->subject_count; ++i)
        if (!write_subject(i)) return false;
    return evaluation_store::save_index(s_store->subjects, s_store->subject_count, s_store->next_id,
                                        s_store->skipped_ids, s_store->skipped_count);
}

void seed()
{
    memset(s_store, 0, sizeof(Store));
    // Asignatura de ejemplo con los rubros que ya existen en "Modificar datos".
    EvalSubject &subject = s_store->subjects[0];
    snprintf(subject.name, sizeof(subject.name), "Espa\xC3\xB1" "ol");
    subject.color = 0;
    static const char *const NAMES[3] = {"Fluidez lectora", "Dictado", "Comprensi\xC3\xB3n lectora"};
    for (uint8_t i = 0; i < 3; ++i) {
        snprintf(s_store->rubrics[0][0][i].name, sizeof(s_store->rubrics[0][0][i].name), "%s", NAMES[i]);
        s_store->rubrics[0][0][i].scale = EvalScale::COUNT;
        s_store->rubrics[0][0][i].color = i;
        s_store->rubrics[0][0][i].kind = static_cast<uint8_t>(i + 1);  // fluidez, dictado, comprension
    }
    s_store->rubric_count[0][0] = 3;
    subject.id = 1;
    s_store->next_id = 2;
    s_store->subject_count = 1;
}

// Lee la microSD mientras no se haya leido. Si hubo cambios sin tarjeta (s_dirty):
//  - tarjeta vacia: se guardan los cambios;
//  - tarjeta con datos: manda la tarjeta (sobrescribirla perderia lo que ya tenia) y se avisa que los cambios
//    hechos sin tarjeta se descartaron.
void sync_with_card()
{
    if (s_loaded || s_store == nullptr || !evaluation_store::available()) return;
    if (!activity_store::load()) return;  // los ids de rubro nuevos deben superar a los que usan las actividades
    Store *loaded = static_cast<Store *>(heap_caps_calloc(1, sizeof(Store), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (loaded == nullptr) return;
    switch (evaluation_store::load(loaded->subjects, loaded->rubrics, loaded->rubric_count, loaded->subject_count,
                                   loaded->next_id, loaded->skipped_ids, &loaded->skipped_count)) {
    case evaluation_store::LoadResult::LOADED:
        memcpy(s_store, loaded, sizeof(Store));
        s_loaded = true;
        for (uint8_t i = 0; i < s_store->subject_count; ++i) {
            if (!normalize_ids(i))
                s_store->subjects[i].rubric_saved = s_store->subjects[i].rubric_next;
            else if (!write_subject(i))
                note_later("No se pudieron guardar los rubros en la microSD");
        }
        if (s_dirty) {
            s_dirty = false;
            note_later("Se carg\xC3\xB3 la microSD: se descartaron los cambios hechos sin tarjeta");
        } else if (s_store->skipped_count > 0 && !s_skip_warned) {
            s_skip_warned = true;
            note_later("Una asignatura no se pudo leer en la microSD. Se conserva sin cambios");
        }
        break;
    case evaluation_store::LoadResult::EMPTY:
        if (s_dirty) {  // primera vez con esta tarjeta y hay cambios hechos sin ella: se guardan
            if (flush_all()) {
                s_loaded = true;
                s_dirty = false;
                note_later("Cambios guardados en la microSD");
            } else {
                note_later("No se pudo guardar en la microSD");
            }
            break;
        }
        s_loaded = true;  // primera vez con esta tarjeta: se guarda la asignatura de ejemplo
        for (uint8_t i = 0; i < s_store->subject_count; ++i) persist_subject(i);
        persist_index();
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
        seed();
    }
    sync_with_card();
    return true;
}

void warn_unsaved()
{
    s_dirty = true;
    s_unsaved = true;  // se avisa en announce_saved(), una vez por accion y con la pantalla ya dibujada
}

void persist_subject(uint8_t index)
{
    if (!s_loaded) { warn_unsaved(); return; }
    if (index >= s_store->subject_count) return;
    if (write_subject(index))
        s_wrote = true;
    else
        s_failed = true;
}

void persist_index()
{
    if (!s_loaded) { warn_unsaved(); return; }
    if (evaluation_store::save_index(s_store->subjects, s_store->subject_count, s_store->next_id, s_store->skipped_ids,
                                     s_store->skipped_count))
        s_wrote = true;
    else
        s_failed = true;
}

// Avisa el resultado de lo guardado en esta accion (llamar DESPUES de redibujar, para que el aviso quede en la pantalla nueva).
void announce_saved()
{
    if (s_unsaved) teacher_host::note("Sin microSD: cambios sin guardar");
    else if (s_failed) teacher_host::note("No se pudo guardar en la microSD");
    else if (s_wrote) teacher_host::note("Cambios guardados en la microSD");
    s_wrote = s_failed = s_unsaved = false;
}

void redraw() { teacher_host::go(teacher_host::View::EVALUATION); }
void go_step(Step step) { s_step = step; redraw(); }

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
            persist_subject(s_subject);
            go_step(Step::MAIN);
            announce_saved();
        } else if (s_store->subject_count < EVAL_MAX_SUBJECTS) {
            EvalSubject &subject = s_store->subjects[s_store->subject_count];
            memset(&subject, 0, sizeof(subject));
            snprintf(subject.name, sizeof(subject.name), "%s", name);
            subject.color = color;
            subject.icon = icon;
            store_fields(subject, fields, field_count);
            memset(s_store->rubrics[s_store->subject_count], 0, sizeof(s_store->rubrics[0]));
            memset(s_store->rubric_count[s_store->subject_count], 0, sizeof(s_store->rubric_count[0]));
            subject.id = s_store->next_id++;
            s_subject = s_store->subject_count++;
            persist_subject(s_subject);
            persist_index();
            go_step(Step::MAIN);  // la nueva asignatura queda elegida para agregarle rubros
            announce_saved();
        }
        break;
    case EvalBasicFormAction::DELETE_SUBJECT:
        if (s_form_editing && s_subject < s_store->subject_count) {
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
            persist_index();  // primero el indice sin la asignatura; luego su archivo
            if (s_loaded && !evaluation_store::erase_subject(removed_id)) s_failed = true;
        }
        go_step(Step::MAIN);
        announce_saved();
        break;
    }
}

// Se renombro o borro un campo formativo: las asignaturas dejan los que ya no existen y se vuelven a guardar
// (en la microSD los campos van por nombre).
void fields_changed(void *)
{
    if (s_store == nullptr) return;
    for (uint8_t i = 0; i < s_store->subject_count; ++i) {
        EvalSubject &subject = s_store->subjects[i];
        uint8_t kept = 0;
        for (uint8_t j = 0; j < subject.field_count; ++j)
            if (activity_fields::is_active(subject.fields[j])) subject.fields[kept++] = subject.fields[j];
        subject.field_count = kept;
        persist_subject(i);
    }
    announce_saved();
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
        persist_subject(s_subject);
        // La pantalla conserva su lista: recibe los ids nuevos para no pedir otros en el siguiente cambio.
        for (uint8_t i = 0; i < count; ++i) rubrics[i].id = s_store->rubrics[s_subject][s_trimester][i].id;
        if (removed && s_wrote && !s_failed && !s_unsaved) {
            static char message[96];
            if (orphaned == 0)
                snprintf(message, sizeof(message), "Rubro eliminado: ninguna actividad lo usaba");
            else
                snprintf(message, sizeof(message), "Rubro eliminado: %ld %s Sin rubro", static_cast<long>(orphaned),
                         orphaned == 1 ? "actividad qued\xC3\xB3" : "actividades quedaron");
            s_wrote = false;
            teacher_host::note(message);
        } else {
            announce_saved();
        }
        break;
    }
    }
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
