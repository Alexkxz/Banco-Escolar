#include "roster_store.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../data/roster_sd.h"
#include "../storage/sd_manager.h"
#include "student_directory.h"

namespace roster_store {
namespace {

constexpr char MANIFEST[] = "banco_escolar/manifiesto.json";
constexpr char LIST[] = "banco_escolar/alumnos.json";
constexpr char RETIRED[] = "banco_escolar/bajas.json";
constexpr char BACKUP_FOLDER[] = "banco_escolar/respaldo";
constexpr char JOURNAL[] = "banco_escolar/respaldo/pendiente.json";
constexpr char ROOT_PREFIX[] = "banco_escolar/";

constexpr size_t PATH_BYTES = 64;
constexpr size_t MAX_FILE_BYTES = 32 * 1024;  // same limit as roster_sd
constexpr size_t MAX_ITEMS = roster::MAX_STUDENTS + 4;
constexpr size_t MANIFEST_DOC_BYTES = 40 * 1024;
constexpr size_t LIST_DOC_BYTES = 16 * 1024;
constexpr size_t STUDENT_DOC_BYTES = 20 * 1024;
constexpr size_t JOURNAL_DOC_BYTES = 12 * 1024;

struct PsramAllocator {
    void *allocate(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
    void deallocate(void *pointer) { heap_caps_free(pointer); }
    void *reallocate(void *pointer, size_t size)
    {
        return heap_caps_realloc(pointer, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
};
using PsramDocument = BasicJsonDocument<PsramAllocator>;

char s_error[128] = "";

bool fail(const char *message)
{
    snprintf(s_error, sizeof(s_error), "%s", message);
    return false;
}

bool write_failed(const char *path, SdFileResult result)
{
    Serial.printf("[Datos] escritura fallida: %s %s\n", path, sd_file_error_name(result.error));
    return fail("No se pudo escribir en la microSD");
}

// ---- files ----
struct FileBuffer {
    char *bytes = nullptr;
    size_t capacity = 0;
    size_t size = 0;
    ~FileBuffer() { heap_caps_free(bytes); }
};

bool on_start(void *context, uint64_t file_size)
{
    auto *buffer = static_cast<FileBuffer *>(context);
    if (file_size == 0 || file_size > MAX_FILE_BYTES) return false;
    buffer->bytes = static_cast<char *>(
        heap_caps_malloc(static_cast<size_t>(file_size), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buffer->bytes == nullptr) return false;
    buffer->capacity = static_cast<size_t>(file_size);
    return true;
}

bool on_chunk(void *context, const uint8_t *data, size_t length)
{
    auto *buffer = static_cast<FileBuffer *>(context);
    if (length > buffer->capacity - buffer->size) return false;
    memcpy(buffer->bytes + buffer->size, data, length);
    buffer->size += length;
    return true;
}

bool file_exists(const char *path, bool &exists)
{
    // fileExists() also finishes or undoes a write of this file that a power cut interrupted.
    const SdFileResult result = sd_manager.fileExists(path, exists);
    if (result.ok()) return true;
    Serial.printf("[Datos] no se pudo consultar: %s %s\n", path, sd_file_error_name(result.error));
    return fail("No se pudo leer la microSD");
}

bool read_bytes(const char *path, FileBuffer &buffer)
{
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult result =
        sd_manager.streamFile(path, on_start, on_chunk, &buffer, false, file_size, streamed);
    if (result.ok() && buffer.size != 0 && buffer.size == buffer.capacity) return true;
    Serial.printf("[Datos] lectura fallida: %s %s\n", path, sd_file_error_name(result.error));
    return fail("No se pudo leer la microSD");
}

bool read_json(const char *path, PsramDocument &document)
{
    FileBuffer buffer;
    if (!read_bytes(path, buffer)) return false;
    if (document.capacity() == 0) return fail("No hay memoria suficiente");
    if (deserializeJson(document, static_cast<const char *>(buffer.bytes), buffer.size)) {
        Serial.printf("[Datos] JSON no valido: %s\n", path);
        return fail("Un archivo de la microSD est\xC3\xA1 da\xC3\xB1" "ado");
    }
    return true;
}

bool write_bytes(const char *path, const char *bytes, size_t size, bool replace = true)
{
    const SdFileResult result =
        sd_manager.writeFile(path, reinterpret_cast<const uint8_t *>(bytes), size, replace);
    if (result.ok() || (!replace && result.error == SdFileError::ALREADY_EXISTS)) return true;
    return write_failed(path, result);
}

void student_path(char *out, size_t size, uint8_t id)
{
    snprintf(out, size, "banco_escolar/alumnos/%02u.json", static_cast<unsigned>(id));
}

// banco_escolar/alumnos/05.json -> banco_escolar/respaldo/<prefix>alumnos_05.json
void backup_path(char *out, size_t size, const char *path, const char *prefix)
{
    const size_t root = sizeof(ROOT_PREFIX) - 1;
    const char *name = strncmp(path, ROOT_PREFIX, root) == 0 ? path + root : path;
    const int used = snprintf(out, size, "%s/%s", BACKUP_FOLDER, prefix);
    size_t length = used > 0 ? static_cast<size_t>(used) : 0;
    for (; *name != '\0' && length + 1 < size; ++name) out[length++] = *name == '/' ? '_' : *name;
    out[length < size ? length : size - 1] = '\0';
}

// ---- transaction ----
struct Transaction {
    struct Item {
        char path[PATH_BYTES];
        char *bytes;
        size_t size;
        bool existed;
    };
    Item *items;
    size_t count = 0;

    Transaction()
        : items(static_cast<Item *>(heap_caps_calloc(MAX_ITEMS, sizeof(Item), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)))
    {
    }
    ~Transaction()
    {
        for (size_t i = 0; items != nullptr && i < count; ++i) heap_caps_free(items[i].bytes);
        heap_caps_free(items);
    }
    Transaction(const Transaction &) = delete;
    Transaction &operator=(const Transaction &) = delete;

    // Keeps the new content of a file; nothing is written until commit().
    bool add(const char *path, PsramDocument &document)
    {
        if (items == nullptr || count >= MAX_ITEMS) return fail("No hay memoria suficiente");
        if (document.overflowed()) return fail("Hay demasiados datos para guardar");
        const size_t size = measureJson(document);
        if (size == 0 || size > MAX_FILE_BYTES) return fail("Hay demasiados datos para guardar");
        char *bytes = static_cast<char *>(heap_caps_malloc(size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (bytes == nullptr) return fail("No hay memoria suficiente");
        serializeJson(document, bytes, size + 1);
        Item &item = items[count++];
        snprintf(item.path, sizeof(item.path), "%s", path);
        item.bytes = bytes;
        item.size = size;
        return true;
    }

    bool add(const char *path, JsonObjectConst object)
    {
        if (items == nullptr || count >= MAX_ITEMS) return fail("No hay memoria suficiente");
        const size_t size = measureJson(object);
        if (size == 0 || size > MAX_FILE_BYTES) return fail("Hay demasiados datos para guardar");
        char *bytes = static_cast<char *>(heap_caps_malloc(size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (bytes == nullptr) return fail("No hay memoria suficiente");
        serializeJson(object, bytes, size + 1);
        Item &item = items[count++];
        snprintf(item.path, sizeof(item.path), "%s", path);
        item.bytes = bytes;
        item.size = size;
        return true;
    }

    bool back_up()
    {
        const SdFileResult folder = sd_manager.createDirectory(BACKUP_FOLDER);
        if (!folder.ok() && folder.error != SdFileError::ALREADY_EXISTS) return write_failed(BACKUP_FOLDER, folder);
        for (size_t i = 0; i < count; ++i) {
            Item &item = items[i];
            if (!file_exists(item.path, item.existed)) return false;
            if (!item.existed) continue;
            FileBuffer previous;
            char copy[PATH_BYTES];
            if (!read_bytes(item.path, previous)) return false;
            backup_path(copy, sizeof(copy), item.path, "");
            if (!write_bytes(copy, previous.bytes, previous.size)) return false;
            backup_path(copy, sizeof(copy), item.path, "original_");
            if (!write_bytes(copy, previous.bytes, previous.size, false)) return false;
        }
        return true;
    }

    bool write_journal()
    {
        PsramDocument journal(JOURNAL_DOC_BYTES);
        JsonArray files = journal.createNestedArray("files");
        for (size_t i = 0; i < count; ++i) {
            JsonObject file = files.createNestedObject();
            file["r"] = static_cast<const char *>(items[i].path);
            file["e"] = items[i].existed;
        }
        if (journal.capacity() == 0 || journal.overflowed()) return fail("No hay memoria suficiente");
        const size_t size = measureJson(journal);
        FileBuffer text;
        text.bytes = static_cast<char *>(heap_caps_malloc(size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (text.bytes == nullptr) return fail("No hay memoria suficiente");
        serializeJson(journal, text.bytes, size + 1);
        return write_bytes(JOURNAL, text.bytes, size);
    }

    bool apply(size_t expected_students)
    {
        for (size_t i = 0; i < count; ++i)
            if (!write_bytes(items[i].path, items[i].bytes, items[i].size)) return false;
        // The same reader that loads the students at start-up must accept the result.
        if (!roster::load() || roster::data() == nullptr || roster::data()->student_count != expected_students) {
            Serial.printf("[Datos] el cambio no paso la lectura: %s\n", roster::error());
            return fail("El cambio no se pudo comprobar y se descart\xC3\xB3");
        }
        const SdFileResult removed = sd_manager.removeFile(JOURNAL);
        if (!removed.ok()) return write_failed(JOURNAL, removed);
        return true;
    }

    bool commit(size_t expected_students)
    {
        if (!back_up() || !write_journal()) return false;  // no school file has changed yet
        if (apply(expected_students)) return true;
        char reason[sizeof(s_error)];
        snprintf(reason, sizeof(reason), "%s", s_error);
        if (!recover()) return fail("No retires la microSD y reinicia el equipo para restaurar los datos");
        return fail(reason);
    }
};

// Every change starts from consistent files and from the committed records.
const roster::Roster *begin_change()
{
    s_error[0] = '\0';
    if (!sd_manager.isReady()) {
        fail("La microSD no est\xC3\xA1 disponible");
        return nullptr;
    }
    if (!recover()) return nullptr;
    const roster::Roster *records = student_directory::records();
    if (records == nullptr) fail("La lista de alumnos a\xC3\xBAn no est\xC3\xA1 lista");
    return records;
}

const roster::StudentData *record_of(const roster::Roster &records, uint8_t id)
{
    for (size_t i = 0; i < records.student_count; ++i)
        if (records.students[i].id == id) return &records.students[i];
    return nullptr;
}

// ---- JSON helpers ----
bool insert_slot(JsonArray array, size_t position)
{
    const size_t size = array.size();
    if (position > size) return false;
    array.add();
    if (array.size() != size + 1) return false;
    for (size_t i = size; i > position; --i) {
        JsonVariant to = array[i];
        JsonVariant from = array[i - 1];
        to.set(from);
    }
    JsonVariant slot = array[position];
    slot.clear();
    return true;
}

bool set_number(JsonArray array, size_t index, int value)
{
    if (index >= array.size()) return false;
    JsonVariant slot = array[index];
    if (value < 0) slot.clear();
    else slot.set(value);
    return true;
}

// First entry dated after `date` (undated ones are skipped).
size_t insert_position(JsonArray entries, const char *date)
{
    size_t i = 0;
    for (JsonObject entry : entries) {
        const char *other = entry["fecha"] | "";
        if (other[0] != '\0' && strcmp(other, date) > 0) break;
        ++i;
    }
    return i;
}

int index_of_date(JsonArray entries, const char *date)
{
    int i = 0;
    for (JsonObject entry : entries) {
        if (strcmp(entry["fecha"] | "", date) == 0) return i;
        ++i;
    }
    return -1;
}

// Trimester of a new date: by month, never before the one of an earlier record.
uint8_t term_for(const roster::Roster &records, const char *date)
{
    const int month = atoi(date + 5);
    uint8_t term = month >= 8 && month <= 11 ? 1 : (month == 12 || month <= 3) ? 2 : 3;
    for (size_t i = 0; i < records.measurement_count; ++i)
        if (records.measurements[i].date[0] != '\0' && strcmp(records.measurements[i].date, date) <= 0 &&
            records.measurements[i].term > term)
            term = records.measurements[i].term;
    for (size_t i = 0; i < records.dictation_count; ++i)
        if (records.dictations[i].date[0] != '\0' && strcmp(records.dictations[i].date, date) <= 0 &&
            records.dictations[i].term > term)
            term = records.dictations[i].term;
    return term > 3 ? 3 : term;
}

// ---- first trimester dictation grade ----
long t1_errors(const roster::Roster &records, const roster::StudentData &student)
{
    long total = 0;
    for (size_t i = 0; i < records.dictation_count; ++i)
        if (records.dictations[i].term == 1 && student.errors[i] > 0) total += student.errors[i];
    return total;
}

// The grade is (words - errors) / words * 10 over the first trimester dictations. The school
// sheet also counts dictations that have words but nothing captured yet, which are not in
// the files: the total is the one that reproduces every stored grade. 0 = no such total.
long graded_words(const roster::Roster &records, long listed)
{
    for (long words = listed > 0 ? listed : 1; words <= listed + 600; ++words) {
        bool fits = true;
        for (size_t s = 0; fits && s < records.student_count; ++s) {
            const roster::StudentData &student = records.students[s];
            if (student.dictation_grade_x100 == roster::NO_DATA) continue;
            const double grade = 1000.0 * (words - t1_errors(records, student)) / words;
            fits = fabs(grade - student.dictation_grade_x100) < 0.51;
        }
        if (fits) return words;
    }
    return 0;
}

}  // namespace

bool recover()
{
    if (!sd_manager.isReady()) return true;  // nothing can be read either
    bool pending = false;
    if (!file_exists(JOURNAL, pending)) return false;
    if (!pending) return true;
    PsramDocument journal(JOURNAL_DOC_BYTES);
    if (!read_json(JOURNAL, journal)) return false;
    Serial.println("[Datos] restaurando un cambio incompleto");
    for (JsonObject file : journal["files"].as<JsonArray>()) {
        const char *path = file["r"] | "";
        if (path[0] == '\0') return fail("No se pudieron restaurar los datos");
        bool exists = false;
        if (!file_exists(path, exists)) return false;
        if (file["e"] | false) {
            char copy[PATH_BYTES];
            backup_path(copy, sizeof(copy), path, "");
            FileBuffer previous;
            if (!read_bytes(copy, previous) || !write_bytes(path, previous.bytes, previous.size)) return false;
        } else if (exists) {
            const SdFileResult removed = sd_manager.removeFile(path);
            if (!removed.ok()) return write_failed(path, removed);
        }
    }
    const SdFileResult removed = sd_manager.removeFile(JOURNAL);
    if (!removed.ok()) return write_failed(JOURNAL, removed);
    return true;
}

bool read_retired(bool (&retired)[MAX_ID + 1])
{
    memset(retired, 0, sizeof(retired));
    bool exists = false;
    if (!file_exists(RETIRED, exists)) return false;
    if (!exists) return true;
    PsramDocument document(LIST_DOC_BYTES);
    if (!read_json(RETIRED, document)) return false;
    for (JsonVariant value : document["ids"].as<JsonArray>()) {
        const int id = value | 0;
        if (id >= 1 && id <= MAX_ID) retired[id] = true;
    }
    return true;
}

bool student_file_exists(uint8_t id, bool &exists)
{
    char path[PATH_BYTES];
    student_path(path, sizeof(path), id);
    return file_exists(path, exists);
}

bool add_student(uint8_t id, const char *name, uint8_t grade)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    if (id < 1 || id > MAX_ID || name == nullptr || name[0] == '\0' || strlen(name) >= roster::NAME_BYTES ||
        grade < 1 || grade > roster::MAX_GRADE)
        return fail("Datos del alumno no v\xC3\xA1lidos");
    if (records->student_count >= roster::MAX_STUDENTS) return fail("Ya no caben m\xC3\xA1s alumnos");
    bool retired[MAX_ID + 1];
    bool has_file = false;
    if (!read_retired(retired) || !student_file_exists(id, has_file)) return false;
    if (record_of(*records, id) != nullptr || retired[id] || has_file)
        return fail("Ese n\xC3\xBAmero de lista ya se us\xC3\xB3");

    Transaction change;
    const size_t total = records->student_count + 1;
    {
        PsramDocument manifest(MANIFEST_DOC_BYTES);
        if (!read_json(MANIFEST, manifest)) return false;
        manifest["alumnos"] = total;
        if (!change.add(MANIFEST, manifest)) return false;
    }
    {
        PsramDocument list(LIST_DOC_BYTES);
        if (!read_json(LIST, list)) return false;
        JsonObject item = list.as<JsonArray>().createNestedObject();
        item["id"] = id;
        item["grado"] = grade;
        item["nombre"] = const_cast<char *>(name);  // char* makes ArduinoJson keep a copy
        if (!change.add(LIST, list)) return false;
    }
    {
        PsramDocument file(STUDENT_DOC_BYTES);
        file["id"] = id;
        JsonArray ppm = file.createNestedArray("ppm");
        for (size_t i = 0; i < records->measurement_count; ++i) ppm.add();
        JsonArray errors = file.createNestedArray("errores");
        for (size_t i = 0; i < records->dictation_count; ++i) errors.add();
        file["calificacion_dictado_t1"] = nullptr;
        file.createNestedArray("comprension");
        char path[PATH_BYTES];
        student_path(path, sizeof(path), id);
        if (!change.add(path, file)) return false;
    }
    return change.commit(total);
}

bool update_student(uint8_t id, const char *name, uint8_t grade)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    if (name == nullptr || name[0] == '\0' || strlen(name) >= roster::NAME_BYTES || grade < 1 ||
        grade > roster::MAX_GRADE)
        return fail("Datos del alumno no v\xC3\xA1lidos");
    PsramDocument list(LIST_DOC_BYTES);
    if (!read_json(LIST, list)) return false;
    bool found = false;
    for (JsonObject item : list.as<JsonArray>()) {
        if ((item["id"] | 0) != id) continue;
        item["grado"] = grade;
        item["nombre"] = const_cast<char *>(name);
        found = true;
    }
    if (!found) return fail("El alumno ya no est\xC3\xA1 en la lista");
    Transaction change;
    return change.add(LIST, list) && change.commit(records->student_count);
}

bool remove_student(uint8_t id)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    if (record_of(*records, id) == nullptr) return fail("El alumno ya no est\xC3\xA1 en la lista");
    if (records->student_count <= 1) return fail("No se puede eliminar al \xC3\xBAltimo alumno");
    bool retired[MAX_ID + 1];
    if (!read_retired(retired)) return false;
    retired[id] = true;

    Transaction change;
    const size_t total = records->student_count - 1;
    {
        PsramDocument manifest(MANIFEST_DOC_BYTES);
        if (!read_json(MANIFEST, manifest)) return false;
        manifest["alumnos"] = total;
        if (!change.add(MANIFEST, manifest)) return false;
    }
    {
        PsramDocument list(LIST_DOC_BYTES);
        if (!read_json(LIST, list)) return false;
        JsonArray items = list.as<JsonArray>();
        for (size_t i = items.size(); i-- > 0;)
            if ((items[i]["id"] | 0) == id) items.remove(i);
        if (!change.add(LIST, list)) return false;
    }
    {
        PsramDocument document(LIST_DOC_BYTES);
        JsonArray ids = document.createNestedArray("ids");
        for (unsigned i = 1; i <= MAX_ID; ++i)
            if (retired[i]) ids.add(i);
        if (!change.add(RETIRED, document)) return false;
    }
    return change.commit(total);
}

bool set_fluency(uint8_t id, int index, const char *date, int16_t ppm)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    if (record_of(*records, id) == nullptr) return fail("El alumno ya no est\xC3\xA1 en la lista");
    if (ppm > 400) return fail("Valor fuera de rango");

    PsramDocument manifest(MANIFEST_DOC_BYTES);
    if (!read_json(MANIFEST, manifest)) return false;
    JsonArray measurements = manifest["velocidad"]["mediciones"];
    if (measurements.isNull() || measurements.size() != records->measurement_count)
        return fail("Los archivos de la microSD no coinciden. Reinicia el equipo");

    if (index < 0 && date != nullptr) index = index_of_date(measurements, date);
    const bool is_new = index < 0;
    Transaction change;
    size_t position = static_cast<size_t>(index);
    if (is_new) {
        if (date == nullptr || strlen(date) != 10) return fail("Fecha no v\xC3\xA1lida");
        if (ppm < 0) return fail("Captura un valor antes de guardar");
        if (measurements.size() >= roster::MAX_MEASUREMENTS) return fail("Ya no caben m\xC3\xA1s mediciones");
        position = insert_position(measurements, date);
        if (!insert_slot(measurements, position)) return fail("No hay memoria suficiente");
        JsonObject entry = measurements[position].to<JsonObject>();
        entry["fecha"] = const_cast<char *>(date);
        entry["trimestre"] = term_for(*records, date);
        if (!change.add(MANIFEST, manifest)) return false;
    } else if (position >= measurements.size()) {
        return fail("Ese registro ya no existe");
    }

    // A new date adds one place to every student; a correction only touches one.
    for (size_t s = 0; s < records->student_count; ++s) {
        const uint8_t other = records->students[s].id;
        if (!is_new && other != id) continue;
        char path[PATH_BYTES];
        student_path(path, sizeof(path), other);
        PsramDocument file(STUDENT_DOC_BYTES);
        if (!read_json(path, file)) return false;
        JsonArray values = file["ppm"];
        if (is_new && !insert_slot(values, position)) return fail("No hay memoria suficiente");
        if (other == id && !set_number(values, position, ppm)) return fail("Ese registro ya no existe");
        if (!change.add(path, file)) return false;
    }
    return change.commit(records->student_count);
}

bool set_dictation(uint8_t id, int index, const char *date, uint16_t words, int16_t errors)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    const roster::StudentData *student = record_of(*records, id);
    if (student == nullptr) return fail("El alumno ya no est\xC3\xA1 en la lista");
    if (words < 1 || words > 1000 || errors > static_cast<int>(words)) return fail("Valor fuera de rango");

    PsramDocument manifest(MANIFEST_DOC_BYTES);
    if (!read_json(MANIFEST, manifest)) return false;
    JsonArray dictations = manifest["dictados"];
    if (dictations.isNull() || dictations.size() != records->dictation_count)
        return fail("Los archivos de la microSD no coinciden. Reinicia el equipo");

    if (index < 0 && date != nullptr) index = index_of_date(dictations, date);
    const bool is_new = index < 0;
    size_t position = static_cast<size_t>(index);
    uint16_t old_words = 0;
    uint8_t term = 0;
    if (is_new) {
        if (date == nullptr || strlen(date) != 10) return fail("Fecha no v\xC3\xA1lida");
        if (errors < 0) return fail("Captura un valor antes de guardar");
        if (dictations.size() >= roster::MAX_DICTATIONS) return fail("Ya no caben m\xC3\xA1s dictados");
        position = insert_position(dictations, date);
        term = term_for(*records, date);
    } else {
        if (position >= records->dictation_count) return fail("Ese registro ya no existe");
        old_words = records->dictations[position].words;
        term = records->dictations[position].term;
        for (size_t s = 0; s < records->student_count; ++s)
            if (records->students[s].id != id && records->students[s].errors[position] > static_cast<int>(words))
                return fail("Otro alumno tiene m\xC3\xA1s errores que esas palabras");
    }
    const bool words_changed = is_new || words != old_words;

    // Totals for the grade, worked out from the committed data.
    long total_words = 0;
    bool regrade = term == 1;
    if (regrade) {
        long listed = 0;
        for (size_t i = 0; i < records->dictation_count; ++i)
            if (records->dictations[i].term == 1) listed += records->dictations[i].words;
        const long counted = graded_words(*records, listed);
        regrade = counted > 0;  // stored grades that follow no single total are left as they are
        if (regrade) {
            long hidden = counted - listed;
            // A dictation that was already counted without being listed is not added twice.
            if (is_new && hidden >= words) hidden -= words;
            total_words = listed + static_cast<long>(words) - (is_new ? 0 : old_words) + hidden;
        }
    }

    Transaction change;
    if (words_changed) {
        if (is_new) {
            if (!insert_slot(dictations, position)) return fail("No hay memoria suficiente");
            JsonObject entry = dictations[position].to<JsonObject>();
            char label[8];
            snprintf(label, sizeof(label), "D-%.2s%.2s", date + 8, date + 5);
            entry["etiqueta"] = static_cast<char *>(label);
            entry["fecha"] = const_cast<char *>(date);
            entry["palabras"] = words;
            entry["trimestre"] = term;
        } else {
            JsonVariant stored = dictations[position]["palabras"];
            stored.set(words);
        }
        if (!change.add(MANIFEST, manifest)) return false;
    }

    for (size_t s = 0; s < records->student_count; ++s) {
        const roster::StudentData &other = records->students[s];
        const bool target = other.id == id;
        const bool graded = regrade && words_changed && other.dictation_grade_x100 != roster::NO_DATA;
        if (!target && !is_new && !graded) continue;
        char path[PATH_BYTES];
        student_path(path, sizeof(path), other.id);
        PsramDocument file(STUDENT_DOC_BYTES);
        if (!read_json(path, file)) return false;
        JsonArray values = file["errores"];
        if (is_new && !insert_slot(values, position)) return fail("No hay memoria suficiente");
        if (target && !set_number(values, position, errors)) return fail("Ese registro ya no existe");
        if (regrade) {
            long sum = t1_errors(*records, other);
            bool captured = other.dictation_grade_x100 != roster::NO_DATA;
            for (size_t i = 0; i < records->dictation_count; ++i)
                if (records->dictations[i].term == 1 && other.errors[i] != roster::NO_DATA &&
                    !(target && !is_new && i == position))
                    captured = true;
            if (target) {
                if (!is_new && other.errors[position] > 0) sum -= other.errors[position];
                if (errors >= 0) {
                    sum += errors;
                    captured = true;
                }
            }
            // A missing dictation counts as no errors; a student with nothing captured has no grade.
            if (captured && total_words > 0 && sum <= total_words)
                file["calificacion_dictado_t1"] =
                    lround(1000.0 * (total_words - sum) / total_words) / 100.0;
        }
        if (!change.add(path, file)) return false;
    }
    return change.commit(records->student_count);
}

bool set_reading(uint8_t id, uint8_t term, uint8_t number, const int16_t (&score_x10)[3], bool remove)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    if (record_of(*records, id) == nullptr) return fail("El alumno ya no est\xC3\xA1 en la lista");
    if (term < 1 || term > 3 || number < 1) return fail("Lectura no v\xC3\xA1lida");
    for (int k = 0; k < 3; ++k)
        if (score_x10[k] > 30) return fail("Valor fuera de rango");

    char path[PATH_BYTES];
    student_path(path, sizeof(path), id);
    PsramDocument file(STUDENT_DOC_BYTES);
    if (!read_json(path, file)) return false;
    JsonArray readings = file["comprension"];
    if (readings.isNull()) return fail("Un archivo de la microSD est\xC3\xA1 da\xC3\xB1" "ado");

    int found = -1;
    size_t position = 0;  // where a new one goes, keeping trimester and number order
    size_t i = 0;
    for (JsonObject item : readings) {
        const int other = (item["trimestre"] | 0) * 100 + (item["lectura"] | 0);
        const int wanted = term * 100 + number;
        if (other == wanted) found = static_cast<int>(i);
        if (other < wanted) position = i + 1;
        ++i;
    }
    if (remove) {
        if (found < 0) return true;
        readings.remove(static_cast<size_t>(found));
    } else {
        if (found < 0) {
            if (readings.size() >= roster::MAX_READINGS) return fail("Ya no caben m\xC3\xA1s lecturas");
            if (!insert_slot(readings, position)) return fail("No hay memoria suficiente");
            readings[position].to<JsonObject>();
            found = static_cast<int>(position);
        }
        JsonObject item = readings[static_cast<size_t>(found)];
        item["trimestre"] = term;
        item["lectura"] = number;
        JsonArray scores = item.createNestedArray("lic");
        for (int k = 0; k < 3; ++k) {
            const int16_t score = score_x10[k];
            if (score < 0) scores.add();
            else if (score % 10 == 0) scores.add(score / 10);
            else scores.add(score / 10.0);
        }
    }
    Transaction change;
    return change.add(path, file) && change.commit(records->student_count);
}

bool apply_files(JsonObjectConst files)
{
    const roster::Roster *records = begin_change();
    if (records == nullptr) return false;
    Transaction change;
    for (JsonPairConst file : files) {
        char path[PATH_BYTES];
        snprintf(path, sizeof(path), "%s%s", ROOT_PREFIX, file.key().c_str());
        if (!change.add(path, file.value().as<JsonObjectConst>())) return false;
    }
    return change.commit(records->student_count);
}

const char *error() { return s_error[0] != '\0' ? s_error : "No se pudo guardar"; }

}  // namespace roster_store
