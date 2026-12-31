#include "teacher_cards.h"

#include <esp_heap_caps.h>
#include <string.h>

#include "../services/card_registry.h"
#include "../services/student_directory.h"
#include "../ui/shared/ui_theme.h"
#include "../ui/teacher/teacher_nfc_screen.h"
#include "teacher_host.h"

namespace teacher_cards {
namespace {

constexpr size_t MAX_ROWS = roster::MAX_STUDENTS;
constexpr size_t INITIALS_BYTES = 9;  // two UTF-8 characters

struct CardList {
    banco_ui::TeacherNfcStudent rows[MAX_ROWS];
    uint8_t ids[MAX_ROWS];
    char initials[MAX_ROWS][INITIALS_BYTES];
    uint8_t count;
};

CardList *s_list = nullptr;  // PSRAM; the screen keeps pointers into it
uint8_t s_target = 0;        // row waiting for a card
banco_ui::TeacherNfcReaderState s_reader = banco_ui::TeacherNfcReaderState::UNKNOWN;

// First character of each of the first two words.
void make_initials(const char *name, char (&out)[INITIALS_BYTES])
{
    size_t length = 0;
    uint8_t words = 0;
    bool word_start = true;
    for (size_t i = 0; name[i] != '\0' && words < 2; ++i) {
        if (name[i] == ' ') { word_start = true; continue; }
        if (!word_start) continue;
        word_start = false;
        ++words;
        out[length++] = name[i];
        for (size_t j = i + 1; (static_cast<uint8_t>(name[j]) & 0xC0) == 0x80 && length < INITIALS_BYTES - 1; ++j)
            out[length++] = name[j];
    }
    out[length] = '\0';
}

bool fill_list()
{
    if (s_list == nullptr)
        s_list = static_cast<CardList *>(heap_caps_calloc(1, sizeof(CardList), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (s_list == nullptr) return false;
    uint8_t count = 0;
    for (size_t i = 0; i < student_directory::count() && count < MAX_ROWS; ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student == nullptr || student->id == 0) continue;
        s_list->ids[count] = student->id;
        make_initials(student->name, s_list->initials[count]);
        s_list->rows[count] = {s_list->initials[count], student->name,
                               card_registry::is_linked(student->id), nullptr, student->photo};
        ++count;
    }
    s_list->count = count;
    return true;
}

void on_action(banco_ui::TeacherNfcAction action, uint8_t index, void *)
{
    switch (action) {
    case banco_ui::TeacherNfcAction::BACK:
        teacher_host::go(teacher_host::View::STUDENTS_MENU);
        break;
    case banco_ui::TeacherNfcAction::TIMEOUT:
        teacher_host::exit_session();
        break;
    case banco_ui::TeacherNfcAction::LINK_REQUESTED:
        s_target = index;
        break;
    case banco_ui::TeacherNfcAction::REMOVE_REQUESTED:
        if (s_list == nullptr || index >= s_list->count) break;
        if (card_registry::remove(s_list->ids[index])) {
            s_list->rows[index].linked = false;
            banco_ui::teacher_nfc_set_linked(index, false);
        } else {
            teacher_host::note("No se pudo quitar la tarjeta");
        }
        break;
    }
}

}  // namespace

void create(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    const bool have_list = fill_list();
    banco_ui::TeacherNfcInfo info = {};
    info.reader_state = s_reader;
    info.students = have_list ? s_list->rows : nullptr;
    info.student_count = have_list ? s_list->count : 0;
    info.demo = false;
    if (!have_list) info.empty_text = "No hay memoria para mostrar la lista";
    else if (!student_directory::ready())
        info.empty_text = "Los alumnos a\xC3\xBAn no se han le\xC3\xAD" "do de la microSD";
    banco_ui::create_teacher_nfc_screen(screen, info, {on_action, nullptr});
    banco_ui::refresh_button_contrast(screen);
}

bool waiting_for_card() { return banco_ui::teacher_nfc_waiting(); }

void show_verifying() { banco_ui::teacher_nfc_show_verifying(); }

void on_card(const uint8_t *uid, uint8_t length)
{
    if (uid == nullptr || !waiting_for_card() || s_list == nullptr || s_target >= s_list->count) return;
    switch (card_registry::link(s_list->ids[s_target], uid, length)) {
    case card_registry::LinkResult::OK:
        s_list->rows[s_target].linked = true;
        banco_ui::teacher_nfc_show_linked();
        break;
    case card_registry::LinkResult::USED_BY_OTHER_STUDENT:
        banco_ui::teacher_nfc_show_rejected("Esa tarjeta ya pertenece a otro alumno");
        break;
    case card_registry::LinkResult::TEACHER_CARD:
        banco_ui::teacher_nfc_show_rejected("Esa es la tarjeta del maestro");
        break;
    case card_registry::LinkResult::WRITE_FAILED:
        banco_ui::teacher_nfc_show_rejected("No se pudo guardar");
        break;
    }
}

void set_reader_ready(bool ready)
{
    s_reader = ready ? banco_ui::TeacherNfcReaderState::CONNECTED
                     : banco_ui::TeacherNfcReaderState::DISCONNECTED;
    banco_ui::teacher_nfc_set_reader_state(s_reader);
}

}  // namespace teacher_cards
