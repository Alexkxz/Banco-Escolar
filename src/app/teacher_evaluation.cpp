#include "teacher_evaluation.h"

#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>

#include "../services/activity_fields.h"
#include "../ui/teacher/evaluation_model.h"
#include "../ui/teacher/teacher_eval_basic_screens.h"
#include "teacher_host.h"

namespace teacher_evaluation {
namespace {

using namespace banco_ui;

enum class Step : uint8_t { MAIN, FORM };

struct Store {
    EvalSubject subjects[EVAL_MAX_SUBJECTS];
    EvalRubric rubrics[EVAL_MAX_SUBJECTS][EVAL_MAX_RUBRICS];
    uint8_t rubric_count[EVAL_MAX_SUBJECTS];
    uint8_t subject_count;
};

Store *s_store = nullptr;  // PSRAM
Step s_step = Step::MAIN;
bool s_form_editing = false;
uint8_t s_subject = 0;

bool ensure()
{
    if (s_store != nullptr) return true;
    s_store = static_cast<Store *>(heap_caps_calloc(1, sizeof(Store), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (s_store == nullptr) return false;
    // Asignatura de ejemplo con los rubros que ya existen en "Modificar datos".
    EvalSubject &subject = s_store->subjects[0];
    snprintf(subject.name, sizeof(subject.name), "Espa\xC3\xB1" "ol");
    subject.color = 0;
    static const char *const NAMES[3] = {"Fluidez lectora", "Dictado", "Comprensi\xC3\xB3n lectora"};
    for (uint8_t i = 0; i < 3; ++i) {
        snprintf(s_store->rubrics[0][i].name, sizeof(s_store->rubrics[0][i].name), "%s", NAMES[i]);
        s_store->rubrics[0][i].scale = EvalScale::COUNT;
        s_store->rubrics[0][i].color = i;
    }
    s_store->rubric_count[0] = 3;
    s_store->subject_count = 1;
    return true;
}

void redraw() { teacher_host::go(teacher_host::View::EVALUATION); }
void go_step(Step step) { s_step = step; redraw(); }

// ---- Formulario ----
void store_fields(EvalSubject &subject, const uint8_t *fields, uint8_t count)
{
    subject.field_count = 0;
    for (uint8_t i = 0; fields != nullptr && i < count && subject.field_count < EVAL_MAX_SUBJECT_FIELDS; ++i)
        if (fields[i] >= 1 && fields[i] <= activity_fields::count()) subject.fields[subject.field_count++] = fields[i];
}

void form_action(EvalBasicFormAction action, const char *name, uint8_t color, const uint8_t *fields,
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
            store_fields(s_store->subjects[s_subject], fields, field_count);
            go_step(Step::MAIN);
        } else if (s_store->subject_count < EVAL_MAX_SUBJECTS) {
            EvalSubject &subject = s_store->subjects[s_store->subject_count];
            memset(&subject, 0, sizeof(subject));
            snprintf(subject.name, sizeof(subject.name), "%s", name);
            subject.color = color;
            store_fields(subject, fields, field_count);
            memset(s_store->rubrics[s_store->subject_count], 0, sizeof(s_store->rubrics[0]));
            s_store->rubric_count[s_store->subject_count] = 0;
            s_subject = s_store->subject_count++;
            go_step(Step::MAIN);  // la nueva asignatura queda elegida para agregarle rubros
        }
        break;
    case EvalBasicFormAction::DELETE_SUBJECT:
        if (s_form_editing && s_subject < s_store->subject_count) {
            for (uint8_t i = s_subject; i + 1 < s_store->subject_count; ++i) {
                s_store->subjects[i] = s_store->subjects[i + 1];
                memcpy(s_store->rubrics[i], s_store->rubrics[i + 1], sizeof(s_store->rubrics[0]));
                s_store->rubric_count[i] = s_store->rubric_count[i + 1];
            }
            --s_store->subject_count;
            memset(&s_store->subjects[s_store->subject_count], 0, sizeof(EvalSubject));
            memset(s_store->rubrics[s_store->subject_count], 0, sizeof(s_store->rubrics[0]));
            s_store->rubric_count[s_store->subject_count] = 0;
        }
        go_step(Step::MAIN);
        break;
    }
}

void create_form(lv_obj_t *screen)
{
    const bool editing = s_form_editing && s_subject < s_store->subject_count;
    EvalBasicFormInfo info = {editing, editing ? s_store->subjects[s_subject].name : nullptr,
                              editing ? s_store->subjects[s_subject].color : static_cast<uint8_t>(s_store->subject_count % EVAL_COLOR_COUNT)};
    info.fields = activity_fields::names();
    info.field_count = activity_fields::count();
    if (editing) {
        info.selected = s_store->subjects[s_subject].fields;
        info.selected_count = s_store->subjects[s_subject].field_count;
    }
    create_teacher_eval_basic_form_screen(screen, info, {form_action, nullptr});
}

// ---- Pantalla principal: fichas de asignatura + rubros ----
void main_action(EvalBasicRubricsAction action, const EvalRubric *rubrics, uint8_t count, void *)
{
    switch (action) {
    case EvalBasicRubricsAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case EvalBasicRubricsAction::TIMEOUT: teacher_host::exit_session(); break;
    case EvalBasicRubricsAction::ADD_SUBJECT:
        if (s_store->subject_count >= EVAL_MAX_SUBJECTS) { teacher_host::note("Ya no caben m\xC3\xA1s asignaturas"); break; }
        s_form_editing = false;
        go_step(Step::FORM);
        break;
    case EvalBasicRubricsAction::CHANGE_VIEW: redraw(); break;
    case EvalBasicRubricsAction::EDIT_SUBJECT:
        s_form_editing = true;
        go_step(Step::FORM);
        break;
    case EvalBasicRubricsAction::SELECT_SUBJECT:  // `count` trae el indice de la ficha
        if (count < s_store->subject_count) { s_subject = count; redraw(); }
        break;
    case EvalBasicRubricsAction::CHANGED:  // se guarda en RAM al aceptar cada cambio (sin redibujar)
        if (rubrics == nullptr || s_subject >= s_store->subject_count || count > EVAL_MAX_RUBRICS) break;
        memset(s_store->rubrics[s_subject], 0, sizeof(s_store->rubrics[0]));
        memcpy(s_store->rubrics[s_subject], rubrics, sizeof(EvalRubric) * count);
        s_store->rubric_count[s_subject] = count;
        break;
    }
}

void create_main(lv_obj_t *screen)
{
    static EvalBasicItem items[EVAL_MAX_SUBJECTS];
    for (uint8_t i = 0; i < s_store->subject_count; ++i) items[i] = {s_store->subjects[i].name, s_store->subjects[i].color};
    const bool any = s_store->subject_count > 0;
    EvalBasicRubricsInfo info = {items, s_store->subject_count, s_subject,
                                 any ? s_store->rubrics[s_subject] : nullptr, any ? s_store->rubric_count[s_subject] : static_cast<uint8_t>(0)};
    create_teacher_eval_basic_rubrics_screen(screen, info, {main_action, nullptr});
}

}  // namespace

void reset()
{
    s_step = Step::MAIN;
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
    case Step::MAIN: create_main(screen); break;
    case Step::FORM: create_form(screen); break;
    }
}

}  // namespace teacher_evaluation
