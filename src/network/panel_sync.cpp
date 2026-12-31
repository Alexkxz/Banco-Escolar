#include "panel_sync.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <atomic>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_rom_crc.h>
#include <mbedtls/base64.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "../data/roster_sd.h"
#include "../esp_lv_adapter_arduino.h"
#include "../services/roster_store.h"
#include "../services/student_directory.h"
#include "../storage/sd_manager.h"

namespace panel_sync {
namespace {

constexpr uint8_t MAX_WRONG_CODES = 5;
constexpr size_t MAX_BODY_BYTES = 200 * 1024;
constexpr size_t MAX_PHOTO_BYTES = 64 * 1024;  // limite de avatar_load
constexpr size_t BODY_DOC_BYTES = 192 * 1024;
constexpr uint32_t LOCK_MS = 3000;

std::atomic<uint32_t> s_session{0};
std::atomic<Status> s_status{Status::OFF};
std::atomic<uint32_t> s_saved{0};
std::atomic<uint8_t> s_wrong{0};
char s_code[7] = "";

struct PsramAllocator {
    void *allocate(size_t size) { return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
    void deallocate(void *pointer) { heap_caps_free(pointer); }
    void *reallocate(void *pointer, size_t size) { return heap_caps_realloc(pointer, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }
};
using PsramDocument = BasicJsonDocument<PsramAllocator>;

// Las pantallas y esta sincronizacion leen y escriben lo mismo: se turnan con el candado de LVGL.
struct UiLock {
    const bool held = esp_lv_adapter_lock(LOCK_MS) == ESP_OK;
    ~UiLock() { if (held) esp_lv_adapter_unlock(); }
};

void headers(WebServer &server)
{
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("X-Content-Type-Options", "nosniff");
}

void reply(WebServer &server, int status, const char *error)
{
    char body[200];
    if (error == nullptr) snprintf(body, sizeof(body), "{\"ok\":true}");
    else snprintf(body, sizeof(body), "{\"error\":\"%s\"}", error);
    headers(server);
    server.send(status, "application/json; charset=utf-8", body);
}

struct File {
    String name;  // relativo a banco_escolar/
    std::vector<uint8_t> bytes;
};

bool read_file(const String &name, std::vector<File> &files)
{
    files.emplace_back();
    files.back().name = name;
    const String path = String("banco_escolar/") + name;
    return sd_manager.readFile(path.c_str(), files.back().bytes).ok() && !files.back().bytes.empty();
}

String student_name(uint8_t id)
{
    char name[24];
    snprintf(name, sizeof(name), "alumnos/%02u.json", static_cast<unsigned>(id));
    return String(name);
}

// Lee lo que se comparte y calcula su huella. Con el candado tomado.
bool snapshot(std::vector<File> &files, uint32_t &revision)
{
    if (!sd_manager.isReady() || !roster_store::recover()) return false;
    const roster::Roster *records = student_directory::records();
    if (records == nullptr) return false;
    files.reserve(records->student_count + 2);
    if (!read_file("manifiesto.json", files) || !read_file("alumnos.json", files)) return false;
    for (size_t i = 0; i < records->student_count; ++i)
        if (!read_file(student_name(records->students[i].id), files)) return false;
    revision = 0;
    for (const File &file : files) revision = esp_rom_crc32_le(revision, file.bytes.data(), file.bytes.size());
    return true;
}

bool photo_path(uint8_t id, char (&path)[40])
{
    snprintf(path, sizeof(path), "banco_escolar/fotos/%u.jpg", static_cast<unsigned>(id));
    bool exists = false;
    return sd_manager.fileExists(path, exists).ok() && exists;
}

void send_data(WebServer &server)
{
    std::vector<File> files;
    std::vector<uint8_t> photos;
    uint32_t revision = 0;
    {
        UiLock lock;
        if (!lock.held || !snapshot(files, revision))
            return reply(server, 503, "La terminal no pudo leer la microSD");
        const roster::Roster *records = student_directory::records();
        for (size_t i = 0; i < records->student_count; ++i) {
            char path[40];
            if (photo_path(records->students[i].id, path)) photos.push_back(records->students[i].id);
        }
    }
    headers(server);
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "application/json; charset=utf-8", "");
    char text[64];
    snprintf(text, sizeof(text), "{\"v\":1,\"rev\":\"%08lx\",\"files\":{", static_cast<unsigned long>(revision));
    server.sendContent(text);
    for (size_t i = 0; i < files.size(); ++i) {
        server.sendContent(String(i == 0 ? "\"" : ",\"") + files[i].name + "\":");
        server.sendContent(reinterpret_cast<const char *>(files[i].bytes.data()), files[i].bytes.size());
    }
    String tail = "},\"photos\":[";
    for (size_t i = 0; i < photos.size(); ++i) tail += String(i == 0 ? "" : ",") + String(photos[i]);
    server.sendContent(tail + "]}");
    server.sendContent("");  // fin de la respuesta por partes
}

uint8_t student_arg(WebServer &server)
{
    const long id = server.arg("id").toInt();
    return id >= 1 && id <= roster_store::MAX_ID ? static_cast<uint8_t>(id) : 0;
}

void send_photo(WebServer &server)
{
    std::vector<uint8_t> bytes;
    {
        UiLock lock;
        char path[40];
        const uint8_t id = student_arg(server);
        if (!lock.held || id == 0 || !photo_path(id, path) || !sd_manager.readFile(path, bytes).ok() ||
            bytes.empty() || bytes.size() > MAX_PHOTO_BYTES)
            return reply(server, 404, "Sin foto");
    }
    headers(server);
    server.setContentLength(bytes.size());
    server.send(200, "image/jpeg", "");
    server.sendContent(reinterpret_cast<const char *>(bytes.data()), bytes.size());
}

void apply(WebServer &server)
{
    const String &body = server.arg("plain");
    if (body.length() == 0 || body.length() > MAX_BODY_BYTES) return reply(server, 413, "Datos no validos");
    PsramDocument document(BODY_DOC_BYTES);
    if (document.capacity() == 0 || deserializeJson(document, body.c_str(), body.length()))
        return reply(server, 400, "Datos no validos");
    const JsonObjectConst changes = document["files"].as<JsonObjectConst>();
    if (changes.isNull() || changes.size() == 0) return reply(server, 400, "No hay cambios");

    UiLock lock;
    std::vector<File> files;
    uint32_t revision = 0;
    if (!lock.held || !snapshot(files, revision)) return reply(server, 503, "La terminal no pudo leer la microSD");
    if (strtoul(server.arg("rev").c_str(), nullptr, 16) != revision)
        return reply(server, 409, "Los datos de la terminal cambiaron. Vuelve a traerlos");
    // Solo el manifiesto y alumnos que ya existen: la lista y los nombres mandan desde la terminal.
    for (JsonPairConst change : changes) {
        bool known = false;
        for (const File &file : files)
            if (file.name == change.key().c_str() && file.name != "alumnos.json") known = true;
        if (!known || !change.value().is<JsonObjectConst>()) return reply(server, 400, "Archivo no permitido");
    }
    if (!roster_store::apply_files(changes)) return reply(server, 500, "La terminal rechazo los datos y no cambio nada");
    student_directory::reload();
    s_saved += changes.size();
    s_status.store(Status::SAVED);
    reply(server, 200, nullptr);
}

void receive_photo(WebServer &server)
{
    const String &body = server.arg("plain");
    const uint8_t id = student_arg(server);
    if (id == 0 || body.length() == 0 || body.length() > MAX_PHOTO_BYTES * 4 / 3 + 8)
        return reply(server, 400, "Foto no valida");
    std::vector<uint8_t> bytes(body.length() * 3 / 4 + 4);
    size_t length = 0;
    if (mbedtls_base64_decode(bytes.data(), bytes.size(), &length,
                              reinterpret_cast<const unsigned char *>(body.c_str()), body.length()) != 0 ||
        length < 4 || length > MAX_PHOTO_BYTES || bytes[0] != 0xFF || bytes[1] != 0xD8)
        return reply(server, 400, "Foto no valida");

    UiLock lock;
    char path[40];
    if (!lock.held || student_directory::find(id) == nullptr) return reply(server, 404, "Alumno desconocido");
    if (photo_path(id, path)) return reply(server, 409, "Ese alumno ya tiene foto");  // nunca se reemplaza
    const SdFileResult folder = sd_manager.createDirectory("banco_escolar/fotos");
    if ((!folder.ok() && folder.error != SdFileError::ALREADY_EXISTS) ||
        !sd_manager.writeFile(path, bytes.data(), length, false).ok())
        return reply(server, 503, "No se pudo guardar la foto");
    if (!student_directory::load_photo(id)) {
        sd_manager.removeFile(path);
        return reply(server, 400, "La terminal no puede mostrar esa foto");
    }
    ++s_saved;
    s_status.store(Status::SAVED);
    reply(server, 200, nullptr);
}

}  // namespace

uint32_t start(char (&code)[7])
{
    snprintf(s_code, sizeof(s_code), "%06lu", static_cast<unsigned long>(esp_random() % 1000000UL));
    memcpy(code, s_code, sizeof(s_code));
    s_wrong.store(0);
    s_saved.store(0);
    const uint32_t session = ++s_session;
    s_status.store(Status::WAITING);
    return session;
}

void stop(uint32_t session)
{
    if (session == s_session.load()) s_status.store(Status::OFF);
}

Status status() { return s_status.load(); }

uint32_t saved_files() { return s_saved.load(); }

bool handle(WebServer &server)
{
    const String uri = server.uri();
    if (!uri.startsWith("/api/sync/")) return false;
    const Status now = s_status.load();
    if (now == Status::OFF || now == Status::BLOCKED) {
        reply(server, 403, "Abre Sincronizar en la terminal");
        return true;
    }
    if (server.arg("code") != s_code) {
        if (++s_wrong >= MAX_WRONG_CODES) s_status.store(Status::BLOCKED);
        reply(server, 401, "Codigo incorrecto");
        return true;
    }
    if (now == Status::WAITING) s_status.store(Status::CONNECTED);
    const HTTPMethod method = server.method();
    if (uri == "/api/sync/data" && method == HTTP_GET) send_data(server);
    else if (uri == "/api/sync/photo" && method == HTTP_GET) send_photo(server);
    else if (uri == "/api/sync/photo" && method == HTTP_POST) receive_photo(server);
    else if (uri == "/api/sync/apply" && method == HTTP_POST) apply(server);
    else reply(server, 404, "Ruta desconocida");
    return true;
}

}  // namespace panel_sync
