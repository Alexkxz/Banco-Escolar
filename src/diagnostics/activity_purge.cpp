#include "activity_purge.h"

#include <Arduino.h>
#include <mbedtls/base64.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../esp_lv_adapter_arduino.h"
#include "../storage/sd_manager.h"
#include "../storage/teacher_activity_store.h"

namespace {

struct Totals {
    uint32_t total = 0, active = 0, finished = 0, cancelled = 0, pending = 0;
};

Totals count_activities()
{
    using namespace activity_store;
    Totals totals;
    for (uint16_t i = 0; i < slot_count(); ++i) {
        const Activity *activity = slot(i);
        if (activity == nullptr) continue;
        ++totals.total;
        if (activity->status == Status::ACTIVE) ++totals.active;
        else if (activity->status == Status::FINISHED) ++totals.finished;
        else ++totals.cancelled;
        for (uint32_t p = 0; p < activity->count; ++p)
            if (activity->participants[p].mark == Mark::PENDING) {
                ++totals.pending;
                break;
            }
    }
    return totals;
}

void print_totals(const Totals &totals)
{
    Serial.printf("[ACT] %lu actividades: %lu activas, %lu finalizadas, %lu canceladas; "
                  "%lu con movimiento sin confirmar; %u archivo(s) dañado(s)\n",
                  static_cast<unsigned long>(totals.total), static_cast<unsigned long>(totals.active),
                  static_cast<unsigned long>(totals.finished), static_cast<unsigned long>(totals.cancelled),
                  static_cast<unsigned long>(totals.pending), static_cast<unsigned>(activity_store::damaged_count()));
}

// Borra una por una; cada archivo desaparece entero, asi que tras un corte basta contar y repetir.
void purge(uint32_t expected)
{
    using namespace activity_store;
    const Totals totals = count_activities();
    print_totals(totals);
    if (totals.total != expected) {
        Serial.println("[ACT] ABORTADO: la cantidad no coincide. No se borro nada.");
        return;
    }
    if (totals.pending != 0) {
        Serial.println("[ACT] ABORTADO: hay movimientos sin confirmar. No se borro nada.");
        return;
    }
    uint32_t erased = 0;
    for (uint16_t i = 0; i < slot_count(); ++i) {
        const Activity *activity = slot(i);
        if (activity == nullptr) continue;
        if ((activity->status == Status::ACTIVE && !set_status(i, Status::CANCELLED, 0)) || !erase(i)) {
            Serial.printf("[ACT] ERROR: se detuvo tras borrar %lu. Repite ACT COUNT.\n", static_cast<unsigned long>(erased));
            return;
        }
        ++erased;
        delay(1);
    }
    Serial.printf("[ACT] LISTO: %lu borradas; siguiente id interno %lu\n", static_cast<unsigned long>(erased),
                  static_cast<unsigned long>(next_id()));
}

// Envia el archivo por partes (puede pasar del limite de lectura completa de la microSD).
bool dump_start(void *context, uint64_t size)
{
    Serial.printf("[DUMP] BEGIN %lu\n", static_cast<unsigned long>(size));
    *static_cast<uint32_t *>(context) = 0;
    return true;
}

bool dump_chunk(void *context, const uint8_t *data, size_t length)
{
    unsigned char text[129];
    for (size_t offset = 0; offset < length; offset += 96) {
        const size_t part = length - offset < 96 ? length - offset : 96;
        size_t written = 0;
        if (mbedtls_base64_encode(text, sizeof(text), &written, data + offset, part) != 0) return false;
        Serial.printf("D:%s\n", reinterpret_cast<const char *>(text));
        Serial.flush();
    }
    *static_cast<uint32_t *>(context) += length;
    return true;
}

void dump_backup(const char *name)
{
    if (strncmp(name, "datos_", 6) != 0 || strchr(name, '/') != nullptr || strstr(name, "..") != nullptr) {
        Serial.println("[DUMP] FALLO: nombre no valido");
        return;
    }
    char path[96];
    snprintf(path, sizeof(path), "respaldos/%s", name);  // BACKUP_DIR de backup_manager.cpp
    uint32_t sent = 0;
    uint64_t size = 0, streamed = 0;
    const SdFileResult result = sd_manager.streamFile(path, dump_start, dump_chunk, &sent, false, size, streamed);
    if (!result.ok() || sent != size) {
        Serial.println("[DUMP] FALLO: no se pudo leer completo");
        return;
    }
    Serial.println("[DUMP] END");
}

}  // namespace

bool activity_purge_command(const char *line)
{
    const bool counting = strcmp(line, "ACT COUNT") == 0;
    const bool purging = strncmp(line, "ACT PURGE ", 10) == 0;
    const bool dumping = strncmp(line, "BACKUP DUMP ", 12) == 0;
    if (!counting && !purging && !dumping) return false;
    if (esp_lv_adapter_lock(5000) != ESP_OK) {
        Serial.println("[ACT] La pantalla esta ocupada; reintenta");
        return true;
    }
    if (dumping)
        dump_backup(line + 12);
    else if (!activity_store::load())
        Serial.println("[ACT] No se pudieron leer las actividades");
    else if (counting)
        print_totals(count_activities());
    else
        purge(strtoul(line + 10, nullptr, 10));
    esp_lv_adapter_unlock();
    return true;
}
