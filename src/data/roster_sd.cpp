#include "roster_sd.h"

#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>

#include "../storage/sd_manager.h"

namespace roster {
namespace {

constexpr size_t MAX_FILE_BYTES = 32 * 1024;
constexpr size_t MANIFEST_DOC_BYTES = 24 * 1024;
constexpr size_t LIST_DOC_BYTES = 12 * 1024;
constexpr size_t STUDENT_DOC_BYTES = 12 * 1024;

struct PsramAllocator {
    void *allocate(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
    void deallocate(void *pointer) { heap_caps_free(pointer); }
    void *reallocate(void *pointer, size_t size)
    {
        return heap_caps_realloc(pointer, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
};
using PsramDocument = BasicJsonDocument<PsramAllocator>;

Roster *s_roster = nullptr;
char s_error[96] = "";

bool fail(const char *reason, const char *path = "")
{
    snprintf(s_error, sizeof(s_error), "%s %s", reason, path);
    return false;
}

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

bool read_json(const char *path, PsramDocument &document)
{
    FileBuffer buffer;
    uint64_t file_size = 0, streamed = 0;
    const SdFileResult result =
        sd_manager.streamFile(path, on_start, on_chunk, &buffer, false, file_size, streamed);
    if (!result.ok() || buffer.size == 0 || buffer.size != buffer.capacity) {
        return fail(sd_file_error_name(result.error), path);
    }
    if (document.capacity() == 0) return fail("sin PSRAM para", path);
    const DeserializationError parsed =
        deserializeJson(document, static_cast<const char *>(buffer.bytes), buffer.size);
    if (parsed) return fail(parsed.c_str(), path);
    return true;
}

// false si el texto falta o no cabe entero (nunca se corta un nombre a media letra).
bool copy_text(char *destination, size_t size, const char *source)
{
    if (source == nullptr || strlen(source) >= size) return false;
    strcpy(destination, source);
    return true;
}

// Lee un número opcional y lo guarda escalado; null -> NO_DATA.
bool scaled(JsonVariantConst value, int scale, int maximum, int16_t &out)
{
    if (value.isNull()) { out = NO_DATA; return true; }
    if (!value.is<float>()) return false;
    const float number = value.as<float>() * scale;
    if (number < 0 || number > maximum) return false;
    out = static_cast<int16_t>(number + 0.5f);
    return true;
}

bool parse_manifest(Roster &out, size_t &expected_students)
{
    static const char PATH[] = "banco_escolar/manifiesto.json";
    PsramDocument document(MANIFEST_DOC_BYTES);
    if (!read_json(PATH, document)) return false;
    if (document["version"].as<int>() != 1) return fail("version no admitida en", PATH);
    expected_students = document["alumnos"].as<size_t>();
    const JsonArrayConst measurements = document["velocidad"]["mediciones"];
    const JsonArrayConst dictations = document["dictados"];
    if (expected_students == 0 || expected_students > MAX_STUDENTS ||
        measurements.size() > MAX_MEASUREMENTS || dictations.size() > MAX_DICTATIONS) {
        return fail("cantidades fuera de rango en", PATH);
    }
    for (JsonObjectConst item : measurements) {
        Measurement &m = out.measurements[out.measurement_count++];
        if (!copy_text(m.date, sizeof(m.date), item["fecha"])) return fail("fecha invalida en", PATH);
        m.term = item["trimestre"];
    }
    for (JsonObjectConst item : dictations) {
        Dictation &d = out.dictations[out.dictation_count++];
        if (!copy_text(d.label, sizeof(d.label), item["etiqueta"]) ||
            !copy_text(d.date, sizeof(d.date), item["fecha"] | "")) {
            return fail("dictado invalido en", PATH);
        }
        d.term = item["trimestre"];
        d.words = item["palabras"];
    }
    for (JsonPairConst pair : document["velocidad"]["niveles_ppm_por_grado"].as<JsonObjectConst>()) {
        const int grade = atoi(pair.key().c_str());
        if (grade < 1 || grade > static_cast<int>(MAX_GRADE)) return fail("grado invalido en", PATH);
        out.cuts[grade] = {pair.value()["cerca_del_estandar_desde"], pair.value()["estandar_desde"],
                           pair.value()["avanzado_desde"]};
        const FluencyCuts &cut = out.cuts[grade];
        if (cut.near_standard_from == 0 || cut.near_standard_from >= cut.standard_from ||
            cut.standard_from >= cut.advanced_from) {
            return fail("niveles de velocidad invalidos en", PATH);
        }
    }
    return true;
}

bool parse_list(Roster &out, size_t expected_students)
{
    static const char PATH[] = "banco_escolar/alumnos.json";
    PsramDocument document(LIST_DOC_BYTES);
    if (!read_json(PATH, document)) return false;
    const JsonArrayConst list = document.as<JsonArrayConst>();
    if (list.size() != expected_students) return fail("numero de alumnos distinto en", PATH);
    for (JsonObjectConst item : list) {
        const int id = item["id"] | 0;
        const int grade = item["grado"] | 0;
        if (id < 1 || id > 99 || grade < 1 || grade > static_cast<int>(MAX_GRADE)) {
            return fail("id o grado invalido en", PATH);
        }
        for (size_t i = 0; i < out.student_count; ++i) {
            if (out.students[i].id == id) return fail("id repetido en", PATH);
        }
        StudentData &student = out.students[out.student_count++];
        student.id = static_cast<uint8_t>(id);
        student.grade = static_cast<uint8_t>(grade);
        if (!copy_text(student.name, sizeof(student.name), item["nombre"])) {
            return fail("nombre invalido o muy largo en", PATH);
        }
    }
    return true;
}

bool parse_student(const Roster &roster, StudentData &student)
{
    char path[40];
    snprintf(path, sizeof(path), "banco_escolar/alumnos/%02u.json", static_cast<unsigned>(student.id));
    PsramDocument document(STUDENT_DOC_BYTES);
    if (!read_json(path, document)) return false;
    const JsonArrayConst ppm = document["ppm"];
    const JsonArrayConst errors = document["errores"];
    const JsonArrayConst readings = document["comprension"];
    if (document["id"].as<int>() != student.id || ppm.size() != roster.measurement_count ||
        errors.size() != roster.dictation_count || readings.size() > MAX_READINGS) {
        return fail("no coincide con el manifiesto", path);
    }
    size_t i = 0;
    for (JsonVariantConst value : ppm) {
        if (!scaled(value, 1, 400, student.ppm[i++])) return fail("ppm invalida en", path);
    }
    i = 0;
    for (JsonVariantConst value : errors) {
        if (!scaled(value, 1, 1000, student.errors[i++])) return fail("errores invalidos en", path);
    }
    if (!scaled(document["calificacion_dictado_t1"], 100, 1000, student.dictation_grade_x100)) {
        return fail("calificacion invalida en", path);
    }
    for (JsonObjectConst item : readings) {
        Reading &reading = student.readings[student.reading_count++];
        reading.term = item["trimestre"];
        reading.number = item["lectura"];
        for (size_t k = 0; k < 3; ++k) {
            int16_t score = NO_DATA;
            if (!scaled(item["lic"][k], 10, 30, score)) return fail("comprension invalida en", path);
            reading.score_x10[k] = static_cast<int8_t>(score);
        }
    }
    return true;
}

}  // namespace

bool load()
{
    s_error[0] = '\0';
    if (!sd_manager.isReady()) return fail("microSD no disponible");
    auto *fresh = static_cast<Roster *>(
        heap_caps_calloc(1, sizeof(Roster), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (fresh == nullptr) return fail("sin PSRAM");
    size_t expected_students = 0;
    bool ok = parse_manifest(*fresh, expected_students) && parse_list(*fresh, expected_students);
    for (size_t i = 0; ok && i < fresh->student_count; ++i) {
        ok = parse_student(*fresh, fresh->students[i]);
    }
    if (!ok) {
        heap_caps_free(fresh);
        return false;
    }
    heap_caps_free(s_roster);
    s_roster = fresh;
    return true;
}

const Roster *data() { return s_roster; }

const StudentData *find(uint8_t id)
{
    if (s_roster == nullptr) return nullptr;
    for (size_t i = 0; i < s_roster->student_count; ++i) {
        if (s_roster->students[i].id == id) return &s_roster->students[i];
    }
    return nullptr;
}

const char *error() { return s_error; }

}  // namespace roster
