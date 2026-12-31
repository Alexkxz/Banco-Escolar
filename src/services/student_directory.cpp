#include "student_directory.h"

#include <Arduino.h>
#include <algorithm>
#include <atomic>
#include <esp_heap_caps.h>
#include <new>
#include <string.h>

#include "../media/avatar_image.h"
#include "roster_store.h"

namespace student_directory {
namespace {

struct Directory {
    size_t count = 0;
    Student students[roster::MAX_STUDENTS];
    AvatarImage photos[roster::MAX_STUDENTS];
    roster::Roster records;
};

Directory *s_directory = nullptr;
std::atomic<bool> s_ready{false};

// Copies the records and rebuilds the alphabetical list, without photos.
size_t publish(const roster::Roster &data)
{
    memcpy(&s_directory->records, &data, sizeof(s_directory->records));
    const size_t total = std::min(data.student_count, roster::MAX_STUDENTS);
    for (size_t i = 0; i < total; ++i) {
        const roster::StudentData &source = data.students[i];
        Student &student = s_directory->students[i];
        student = Student{};
        student.id = source.id;
        student.grade = source.grade;
        strncpy(student.name, source.name, sizeof(student.name) - 1);
        snprintf(student.grade_text, sizeof(student.grade_text), "%u.\xC2\xBA",
                 static_cast<unsigned>(source.grade));
    }
    // Byte order is enough for the roster, which writes names the same way.
    std::sort(s_directory->students, s_directory->students + total,
              [](const Student &a, const Student &b) { return strcmp(a.name, b.name) < 0; });
    return total;
}

}  // namespace

bool load()
{
    if (s_ready.load()) return true;
    if (!roster_store::recover()) return false;  // a change cut by a power failure
    if (!roster::load()) return false;
    const roster::Roster *data = roster::data();
    if (data == nullptr || data->student_count == 0) return false;
    if (s_directory == nullptr) {
        void *memory = heap_caps_calloc(1, sizeof(Directory), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (memory == nullptr) return false;
        s_directory = new (memory) Directory();
    }
    const size_t total = publish(*data);
    unsigned photos = 0;
    for (size_t i = 0; i < total; ++i) {
        char path[48];
        snprintf(path, sizeof(path), "banco_escolar/fotos/%u.jpg",
                 static_cast<unsigned>(s_directory->students[i].id));
        if (avatar_load(path, s_directory->photos[i])) {
            s_directory->students[i].photo = &s_directory->photos[i].dsc;
            ++photos;
        }
    }
    s_directory->count = total;
    s_ready.store(true);
    Serial.printf("[Alumnos] %u cargados de la microSD, %u con foto\n",
                  static_cast<unsigned>(total), photos);
    return true;
}

bool reload()
{
    if (!ready()) return false;
    const roster::Roster *data = roster::data();
    if (data == nullptr || data->student_count == 0) return false;
    uint8_t ids[roster::MAX_STUDENTS];
    const lv_img_dsc_t *photos[roster::MAX_STUDENTS];
    const size_t before = s_directory->count;
    for (size_t i = 0; i < before; ++i) {
        ids[i] = s_directory->students[i].id;
        photos[i] = s_directory->students[i].photo;
    }
    const size_t total = publish(*data);
    for (size_t i = 0; i < total; ++i)
        for (size_t k = 0; k < before; ++k)
            if (s_directory->students[i].id == ids[k]) s_directory->students[i].photo = photos[k];
    s_directory->count = total;
    return true;
}

bool load_photo(uint8_t id)
{
    if (!ready()) return false;
    Student *student = nullptr;
    for (size_t i = 0; i < s_directory->count; ++i)
        if (s_directory->students[i].id == id) student = &s_directory->students[i];
    if (student == nullptr) return false;
    if (student->photo != nullptr) return true;
    for (AvatarImage &slot : s_directory->photos) {
        if (slot.pixels != nullptr) continue;
        char path[48];
        snprintf(path, sizeof(path), "banco_escolar/fotos/%u.jpg", static_cast<unsigned>(id));
        if (!avatar_load(path, slot)) return false;
        student->photo = &slot.dsc;
        return true;
    }
    return false;
}

bool ready() { return s_ready.load(); }

const roster::Roster *records() { return ready() ? &s_directory->records : nullptr; }

size_t count() { return ready() ? s_directory->count : 0; }

const Student *at(size_t index)
{
    return index < count() ? &s_directory->students[index] : nullptr;
}

const Student *find(uint8_t id)
{
    for (size_t i = 0; i < count(); ++i)
        if (s_directory->students[i].id == id) return &s_directory->students[i];
    return nullptr;
}

}  // namespace student_directory
