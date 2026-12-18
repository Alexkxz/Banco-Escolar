#pragma once
#include <stddef.h>

// Respaldo diario de los datos locales (LittleFS /data) en la microSD.
// Un archivo por día: respaldos/datos_AAAA-MM-DD.respaldo, con CRC por sección y total.
// Se conservan los últimos BACKUP_KEEP_COUNT; el más viejo se borra tras verificar el nuevo.
constexpr size_t BACKUP_KEEP_COUNT = 14;

enum class BackupResult : unsigned char {
    OK,
    ALREADY_DONE_TODAY,   // solo backup_run_if_due()
    NO_TIME,              // hora sin sincronizar: no se respalda con fecha dudosa
    SD_NOT_READY,
    INTERNAL_NOT_READY,
    TOO_LARGE,
    NO_MEMORY,
    READ_FAILED,
    WRITE_FAILED,
    VERIFY_FAILED,
};

const char *backup_result_name(BackupResult result);

// Hace el respaldo ahora (aunque ya exista el de hoy: lo reemplaza) y rota los viejos.
BackupResult backup_run_now(bool verbose = true);
// Hace el respaldo solo si hoy aún no existe. Para llamarse desde el ciclo principal.
BackupResult backup_run_if_due();
// Imprime los respaldos que hay en la SD.
void backup_list();
// Relee un respaldo de la SD y comprueba todos los CRC. `name` = nombre de archivo.
bool backup_verify(const char *name);
