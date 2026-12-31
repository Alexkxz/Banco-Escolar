#include "teacher_students.h"

#include <esp_heap_caps.h>

#include "../services/card_registry.h"
#include "../services/student_directory.h"
#include "../ui/teacher/teacher_students_menu_screen.h"
#include "../ui/teacher/teacher_students_screen.h"
#include "../ui/shared/ui_theme.h"
#include "teacher_data.h"
#include "teacher_host.h"

namespace teacher_students {
namespace {

banco_ui::TeacherStudentRow *s_rows = nullptr;  // PSRAM; the screen keeps pointers into it

uint16_t s_count = 0;

// Opens the form for a new student (0) or for the one with that list number.
void open_form(uint8_t id)
{
    if (!student_directory::ready()) {
        teacher_host::note("La lista de alumnos a\xC3\xBAn no est\xC3\xA1 lista");
    } else if (id == 0 && student_directory::count() >= roster::MAX_STUDENTS) {
        teacher_host::note("Ya no caben m\xC3\xA1s alumnos");
    } else {
        teacher_data::select_student(id);
        teacher_host::go(teacher_host::View::STUDENT_FORM);
    }
}

void on_action(banco_ui::TeacherStudentsAction action, size_t index, void *)
{
    switch (action) {
    case banco_ui::TeacherStudentsAction::BACK: teacher_host::go(teacher_host::View::STUDENTS_MENU); break;
    case banco_ui::TeacherStudentsAction::TIMEOUT: teacher_host::exit_session(); break;
    case banco_ui::TeacherStudentsAction::ADD_STUDENT: open_form(0); break;
    case banco_ui::TeacherStudentsAction::EDIT_STUDENT:
        if (s_rows != nullptr && index < s_count) open_form(s_rows[index].list_number);
        break;
    }
}

void on_menu_action(banco_ui::TeacherStudentsMenuAction action, void *)
{
    switch (action) {
    case banco_ui::TeacherStudentsMenuAction::BACK: teacher_host::go(teacher_host::View::HOME); break;
    case banco_ui::TeacherStudentsMenuAction::MANAGE: teacher_host::go(teacher_host::View::STUDENTS); break;
    case banco_ui::TeacherStudentsMenuAction::CARDS: teacher_host::go(teacher_host::View::CARDS); break;
    case banco_ui::TeacherStudentsMenuAction::TIMEOUT: teacher_host::exit_session(); break;
    }
}

}  // namespace

void create_menu(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    banco_ui::create_teacher_students_menu_screen(screen, {on_menu_action, nullptr});
    banco_ui::refresh_button_contrast(screen);
}

void create(lv_obj_t *screen)
{
    if (screen == nullptr) return;
    if (s_rows == nullptr)
        s_rows = static_cast<banco_ui::TeacherStudentRow *>(heap_caps_calloc(
            roster::MAX_STUDENTS, sizeof(banco_ui::TeacherStudentRow), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    uint16_t count = 0;
    s_count = 0;
    for (size_t i = 0; s_rows != nullptr && i < student_directory::count() && count < roster::MAX_STUDENTS; ++i) {
        const student_directory::Student *student = student_directory::at(i);
        if (student == nullptr) continue;
        s_rows[count++] = {student->name, student->grade_text, student->id, card_registry::is_linked(student->id), student->photo};
    }
    s_count = count;
    const banco_ui::TeacherStudentsInfo info = {s_rows, count, static_cast<uint16_t>(roster::MAX_STUDENTS)};
    banco_ui::create_teacher_students_screen(screen, info, {on_action, nullptr});
}

}  // namespace teacher_students
