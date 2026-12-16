#include "sd_push.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdlib.h>
#include <string.h>

#include "../storage/sd_manager.h"

namespace {

constexpr size_t PUSH_MAX_BYTES = 256U * 1024U;
constexpr uint32_t PUSH_IDLE_TIMEOUT_MS = 5000;
constexpr size_t PUSH_BLOCK_BYTES = 64;
constexpr char PUSH_ROOT[] = "banco_escolar/";

uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1U) ^ (0xEDB88320U & (0U - (crc & 1U)));
    }
    return crc;
}

bool path_allowed(const char *path)
{
    if (strncmp(path, PUSH_ROOT, sizeof(PUSH_ROOT) - 1U) != 0) return false;
    const size_t length = strlen(path);
    if (length <= sizeof(PUSH_ROOT) - 1U || length > 64U) return false;
    if (path[length - 1U] == '/') return false;
    for (const char *p = path; *p; ++p) {
        const char c = *p;
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '_' || c == '-' || c == '.' || c == '/';
        if (!ok) return false;
    }
    // Sin componentes vacíos ni que empiecen con punto (evita "..", ".tmp", ".bak" ocultos).
    const char *component = path;
    while (*component) {
        const char *end = strchr(component, '/');
        const size_t len = end ? static_cast<size_t>(end - component) : strlen(component);
        if (len == 0 || component[0] == '.') return false;
        if (!end) break;
        component = end + 1;
    }
    const char *dot = strrchr(path, '.');
    if (dot && (strcmp(dot, ".tmp") == 0 || strcmp(dot, ".bak") == 0)) return false;
    return true;
}

bool ensure_parent_directories(const char *path)
{
    char partial[100];
    size_t length = 0;
    for (const char *p = path; *p; ++p) {
        if (*p == '/' && length > 0) {
            partial[length] = 0;
            const SdFileResult r = sd_manager.createDirectory(partial);
            if (!r.ok() && r.error != SdFileError::ALREADY_EXISTS) {
                Serial.printf("[PUSH] FALLO carpeta %s: %s (errno=%d)\n", partial,
                              sd_file_error_name(r.error), r.system_error);
                return false;
            }
        }
        if (length + 1 >= sizeof(partial)) return false;
        partial[length++] = *p;
    }
    return true;
}

struct CrcCtx {
    uint32_t crc = 0xFFFFFFFFU;
    uint64_t bytes = 0;
};

bool crc_start(void *, uint64_t) { return true; }

bool crc_chunk(void *context, const uint8_t *data, size_t length)
{
    auto *c = static_cast<CrcCtx *>(context);
    c->crc = crc_update(c->crc, data, length);
    c->bytes += length;
    return true;
}

}  // namespace

void sd_push_receive(const char *arguments)
{
    // Formato: "<bytes> <crc32 hex> <ruta>"
    char *end = nullptr;
    const unsigned long size = strtoul(arguments, &end, 10);
    if (end == arguments || *end != ' ') { Serial.println("[PUSH] FALLO: formato `SD PUSH <bytes> <crc32 hex> <ruta>`."); return; }
    const char *crc_text = end + 1;
    const unsigned long expected_crc = strtoul(crc_text, &end, 16);
    if (end == crc_text || *end != ' ') { Serial.println("[PUSH] FALLO: formato `SD PUSH <bytes> <crc32 hex> <ruta>`."); return; }
    const char *path = end + 1;

    if (size == 0 || size > PUSH_MAX_BYTES) {
        Serial.printf("[PUSH] FALLO: tamaño %lu fuera de 1..%u bytes.\n", size, static_cast<unsigned>(PUSH_MAX_BYTES));
        return;
    }
    if (!path_allowed(path)) { Serial.println("[PUSH] FALLO: ruta no permitida (solo banco_escolar/..., sin '..' ni ocultos)."); return; }
    if (!sd_manager.isReady()) { Serial.printf("[PUSH] FALLO: microSD no montada (%s).\n", sd_manager.errorName()); return; }

    uint8_t *buffer = static_cast<uint8_t *>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buffer == nullptr) { Serial.println("[PUSH] FALLO: sin PSRAM para el archivo."); return; }

    Serial.printf("[PUSH] LISTO %s\n", path);
    Serial.flush();
    size_t received = 0, acked = 0;
    uint32_t last = millis();
    while (received < size) {
        const int available = Serial.available();
        if (available > 0) {
            const size_t want = size - received;
            const size_t count = Serial.readBytes(buffer + received, static_cast<size_t>(available) < want ? available : want);
            received += count;
            if (count > 0) {
                last = millis();
                // Control de flujo: confirma cada bloque de PUSH_BLOCK_BYTES para que el host
                // nunca tenga más de un bloque en tránsito (el búfer USB es de 256 B).
                while (acked + PUSH_BLOCK_BYTES <= received) { Serial.print('+'); Serial.flush(); acked += PUSH_BLOCK_BYTES; }
            }
        } else if (millis() - last > PUSH_IDLE_TIMEOUT_MS) {
            break;
        } else {
            delay(1);
        }
    }
    if (received != size) {
        Serial.printf("[PUSH] FALLO: llegaron %u de %lu bytes (tiempo agotado).\n", static_cast<unsigned>(received), size);
        heap_caps_free(buffer);
        return;
    }
    const uint32_t actual_crc = crc_update(0xFFFFFFFFU, buffer, size) ^ 0xFFFFFFFFU;
    if (actual_crc != static_cast<uint32_t>(expected_crc)) {
        Serial.printf("[PUSH] FALLO: CRC de transporte esperado=%08lX recibido=%08lX.\n", expected_crc,
                      static_cast<unsigned long>(actual_crc));
        heap_caps_free(buffer);
        return;
    }

    bool ok = ensure_parent_directories(path);
    if (ok) {
        const uint32_t started = millis();
        SdFileResult r = sd_manager.writeFile(path, buffer, size, true);
        if (!r.ok()) {
            Serial.printf("[PUSH] FALLO escritura %s: %s (errno=%d)\n", path, sd_file_error_name(r.error), r.system_error);
            ok = false;
        } else {
            CrcCtx check;
            uint64_t file_size = 0, streamed = 0;
            r = sd_manager.streamFile(path, crc_start, crc_chunk, &check, false, file_size, streamed);
            const uint32_t read_crc = check.crc ^ 0xFFFFFFFFU;
            if (!r.ok() || check.bytes != size || read_crc != actual_crc) {
                Serial.printf("[PUSH] FALLO verificación %s: leídos=%llu CRC=%08lX (esperado %08lX).\n", path,
                              static_cast<unsigned long long>(check.bytes), static_cast<unsigned long>(read_crc),
                              static_cast<unsigned long>(actual_crc));
                ok = false;
            } else {
                Serial.printf("[PUSH] OK %s %lu bytes CRC=%08lX (%lu ms)\n", path, size,
                              static_cast<unsigned long>(actual_crc), static_cast<unsigned long>(millis() - started));
            }
        }
    }
    heap_caps_free(buffer);
    (void)ok;
}
