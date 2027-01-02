#include "evaluation_store.h"

#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "../storage/ota_maintenance_gate.h"
#include "../storage/sd_manager.h"
#include "../storage/storage_manager.h"
#include "activity_fields.h"

namespace evaluation_store {
namespace {

using namespace banco_ui;

constexpr const char *ROOT_DIR = "banco_escolar";
constexpr const char *DIR = "banco_escolar/evaluacion";
constexpr const char *INDEX_PATH = "banco_escolar/evaluacion/indice.json";
constexpr size_t DOCUMENT_BYTES = 10240;  // 36 rubros con id

void subject_path(uint16_t id, char *out, size_t size)
{
    snprintf(out, size, "%s/asig_%u.json", DIR, static_cast<unsigned>(id));
}

bool ensure_directory()
{
    SdFileResult r = sd_manager.createDirectory(ROOT_DIR);
    if (!r.ok() && r.error != SdFileError::ALREADY_EXISTS) return false;
    r = sd_manager.createDirectory(DIR);
    return r.ok() || r.error == SdFileError::ALREADY_EXISTS;
}

bool write_json(const char *path, const JsonDocument &document)
{
    String text;
    if (serializeJson(document, text) == 0 || document.overflowed()) return false;
    if (!ensure_directory()) return false;
    return sd_manager.writeFile(path, text, true).ok();
}

bool read_json(const char *path, DynamicJsonDocument &document)
{
    std::vector<uint8_t> bytes;
    if (!sd_manager.readFile(path, bytes).ok() || bytes.empty()) return false;
    return deserializeJson(document, bytes.data(), bytes.size()) == DeserializationError::Ok;
}

void copy_text(char *out, size_t size, const char *text)
{
    snprintf(out, size, "%s", text != nullptr ? text : "");
}

uint8_t parse_rubrics(JsonArrayConst items, EvalRubric *rubrics)
{
    uint8_t count = 0;
    for (JsonObjectConst item : items) {
        if (count >= MAX_RUBRICS) break;
        EvalRubric &rubric = rubrics[count++];
        copy_text(rubric.name, sizeof(rubric.name), item["n"] | "");
        const uint8_t percent = item["p"] | 0;
        rubric.percent = percent > 100 ? 100 : percent;
        const uint8_t rubric_color = item["c"] | 0;
        rubric.color = rubric_color < EVAL_COLOR_COUNT ? rubric_color : 0;
        rubric.scale = EvalScale::COUNT;
        rubric.kind = eval_kind_from_key(item["k"] | "");
        const uint32_t id = item["id"] | 0UL;
        rubric.id = id <= 65535UL ? static_cast<uint16_t>(id) : 0;
    }
    return count;
}

bool parse_subject(const JsonDocument &document, EvalSubject &subject, EvalRubric (*rubrics)[MAX_RUBRICS],
                   uint8_t *rubric_count)
{
    memset(&subject, 0, sizeof(subject));
    memset(rubrics, 0, sizeof(EvalRubric) * MAX_RUBRICS * TRIMESTERS);
    memset(rubric_count, 0, TRIMESTERS);
    const char *name = document["nombre"] | "";
    if (name[0] == '\0') return false;
    subject.id = document["id"] | 0;
    copy_text(subject.name, sizeof(subject.name), name);
    const uint8_t color = document["color"] | 0;
    subject.color = color < EVAL_COLOR_COUNT ? color : 0;
    subject.icon = eval_icon_from_key(document["icono"] | "");
    subject.rubric_next = document["sig_r"] | 0UL;
    for (JsonVariantConst field : document["campos"].as<JsonArrayConst>()) {
        if (subject.field_count >= EVAL_MAX_SUBJECT_FIELDS) break;
        const char *field_name = field | "";
        if (field_name[0] == '\0') continue;
        uint8_t number = activity_fields::find(field_name);
        if (number == 0) {
            const int added = activity_fields::add(field_name);
            number = added > 0 ? static_cast<uint8_t>(added) : 0;
        }
        if (number != 0) subject.fields[subject.field_count++] = number;
    }
    if (document["trim"].is<JsonArrayConst>()) {
        uint8_t t = 0;
        for (JsonArrayConst items : document["trim"].as<JsonArrayConst>()) {
            if (t >= TRIMESTERS) break;
            rubric_count[t] = parse_rubrics(items, rubrics[t]);
            ++t;
        }
    } else {  // formato anterior: una sola lista de rubros = trimestre 1
        rubric_count[0] = parse_rubrics(document["rubros"].as<JsonArrayConst>(), rubrics[0]);
    }
    for (uint8_t t = 0; t < TRIMESTERS; ++t) {
        uint8_t sum = 0;
        for (uint8_t i = 0; i < rubric_count[t]; ++i) sum = static_cast<uint8_t>(sum + rubrics[t][i].percent);
        subject.rubric_count[t] = rubric_count[t];
        subject.percent_sum[t] = sum;
    }
    return subject.id != 0;
}

}  // namespace

bool available()
{
    return !ota_maintenance_active.load() && storage_manager.isReady() && sd_manager.isReady();
}

LoadResult load(EvalSubject *subjects, EvalRubric (*rubrics)[TRIMESTERS][MAX_RUBRICS],
                uint8_t (*rubric_count)[TRIMESTERS], uint8_t &count, uint16_t &next_id,
                uint16_t *skipped_ids, uint8_t *skipped_count)
{
    count = 0;
    next_id = 1;
    if (skipped_count != nullptr) *skipped_count = 0;
    // Un archivo ilegible se omite de la lista pero su id se anota: asi el indice no lo pierde al guardarse.
    auto skip = [&](uint16_t id) {
        if (skipped_ids == nullptr || skipped_count == nullptr || *skipped_count >= MAX_SUBJECTS) return;
        skipped_ids[(*skipped_count)++] = id;
        if (id >= next_id) next_id = static_cast<uint16_t>(id + 1);
    };
    if (!available()) return LoadResult::UNAVAILABLE;
    bool exists = false;
    if (!sd_manager.fileExists(INDEX_PATH, exists).ok()) return LoadResult::UNAVAILABLE;
    if (!exists) {
        // Sin indice pero con asignaturas: no es una tarjeta vacia; no se debe crear un indice encima.
        std::vector<SdFileInfo> entries;
        const SdFileResult listed = sd_manager.listDirectory(DIR, entries);
        if (!listed.ok() && listed.error != SdFileError::NOT_FOUND) return LoadResult::UNAVAILABLE;
        for (const SdFileInfo &entry : entries)
            if (!entry.is_directory && strncmp(entry.name.c_str(), "asig_", 5) == 0) return LoadResult::UNAVAILABLE;
        return LoadResult::EMPTY;
    }

    DynamicJsonDocument index(2048);
    if (!read_json(INDEX_PATH, index)) return LoadResult::UNAVAILABLE;
    if (!index["asig"].is<JsonArrayConst>()) return LoadResult::UNAVAILABLE;
    next_id = index["sig"] | 1;
    if (next_id == 0) next_id = 1;
    DynamicJsonDocument document(DOCUMENT_BYTES);
    for (JsonVariantConst entry : index["asig"].as<JsonArrayConst>()) {
        if (count >= MAX_SUBJECTS) break;
        const uint16_t id = entry | 0;
        if (id == 0) continue;
        char path[64];
        subject_path(id, path, sizeof(path));
        document.clear();
        if (!read_json(path, document)) { skip(id); continue; }  // archivo perdido o danado: se omite, no se borra
        EvalSubject subject;
        EvalRubric parsed[TRIMESTERS][MAX_RUBRICS];
        uint8_t parsed_count[TRIMESTERS] = {};
        if (!parse_subject(document, subject, parsed, parsed_count)) { skip(id); continue; }
        subject.id = id;
        subjects[count] = subject;
        memcpy(rubrics[count], parsed, sizeof(parsed));
        memcpy(rubric_count[count], parsed_count, sizeof(parsed_count));
        if (id >= next_id) next_id = static_cast<uint16_t>(id + 1);
        ++count;
    }
    return LoadResult::LOADED;
}

bool save_subject(const EvalSubject &subject, const EvalRubric (*rubrics)[MAX_RUBRICS], const uint8_t *rubric_count)
{
    if (!available() || subject.id == 0) return false;
    DynamicJsonDocument document(DOCUMENT_BYTES);
    document["v"] = 2;
    document["id"] = subject.id;
    document["nombre"] = subject.name;
    document["sig_r"] = subject.rubric_next;
    document["color"] = subject.color;
    if (subject.icon != 0) document["icono"] = eval_icon_key(subject.icon);
    JsonArray fields = document.createNestedArray("campos");
    for (uint8_t i = 0; i < subject.field_count; ++i) {
        const char *name = activity_fields::name_of(subject.fields[i]);
        if (name != nullptr && name[0] != '\0') fields.add(name);
    }
    JsonArray trimesters = document.createNestedArray("trim");
    for (uint8_t t = 0; t < TRIMESTERS; ++t) {
        JsonArray items = trimesters.createNestedArray();
        for (uint8_t i = 0; i < rubric_count[t] && i < MAX_RUBRICS; ++i) {
            JsonObject item = items.createNestedObject();
            item["id"] = rubrics[t][i].id;
            item["n"] = rubrics[t][i].name;
            item["p"] = rubrics[t][i].percent;
            item["c"] = rubrics[t][i].color;
            if (rubrics[t][i].kind != 0) item["k"] = eval_kind_key(rubrics[t][i].kind);
        }
    }
    char path[64];
    subject_path(subject.id, path, sizeof(path));
    return write_json(path, document);
}

bool save_index(const EvalSubject *subjects, uint8_t count, uint16_t next_id,
                const uint16_t *skipped_ids, uint8_t skipped_count)
{
    if (!available()) return false;
    DynamicJsonDocument document(2048);
    document["v"] = 1;
    document["sig"] = next_id;
    JsonArray ids = document.createNestedArray("asig");
    for (uint8_t i = 0; i < count; ++i) ids.add(subjects[i].id);
    for (uint8_t i = 0; skipped_ids != nullptr && i < skipped_count; ++i) ids.add(skipped_ids[i]);
    return write_json(INDEX_PATH, document);
}

bool erase_subject(uint16_t id)
{
    if (!available() || id == 0) return false;
    char path[64];
    subject_path(id, path, sizeof(path));
    const SdFileResult r = sd_manager.removeFile(path);
    return r.ok() || r.error == SdFileError::NOT_FOUND;
}

}  // namespace evaluation_store
