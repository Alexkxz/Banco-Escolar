#pragma once

#include <stddef.h>
#include <stdint.h>

// Actividades del maestro (premios y cobros) guardadas en LittleFS, un archivo por actividad:
// /data/tact_NN.bin. Un archivo se reemplaza completo (archivo temporal + renombrar): tras un
// corte de luz queda la version anterior o la nueva. Llamar solo desde la tarea de LVGL.
//
// FORMATO v2 (2026-12-30, regla del usuario: no hay limite de actividades ni de alumnos):
//   - sin tope de 40 actividades (el indice del archivo es de 16 bits; el limite real es la flash);
//   - la lista de alumnos de la actividad es de tamano variable (16 bytes por alumno) y
//     `student_id` es de 16 bits;
//   - guarda la liga con Evaluacion: asignatura (id estable), numero, trimestre y rubro.
// v3 (2026-12-31): guarda el id del rubro (16 bits) en vez de su posicion; mismo tamano. En un
// archivo v2 la posicion no se convierte: se lee "Sin rubro".
// Los archivos v1 (728 bytes, 40 alumnos fijos) se leen tal cual y se pasan a v2 la primera vez
// que se guardan de nuevo; no hay una migracion masiva que pueda dejarlos a medias.
namespace activity_store {

constexpr uint16_t MAX_SLOTS = 60000;  // tope tecnico del numero de archivo; la flash se llena antes
constexpr size_t NAME_BYTES = 40;

enum class Kind : uint8_t { REWARD, CHARGE };
enum class Status : uint8_t { ACTIVE, FINISHED, CANCELLED };

// PENDING is written before the money moves: after a failure or a power cut the movement
// `movement_id` tells whether it happened.
enum class Mark : uint8_t { NONE, PENDING, DONE };

struct Participant {
    uint64_t movement_id;  // PENDING: the id the movement will take. DONE: the id it took
    uint16_t student_id;
    Mark mark;
    uint8_t reserved[5];
};
static_assert(sizeof(Participant) == 16, "activity participant layout");

// Copia en memoria de una actividad. `participants` apunta a memoria de la propia cache: no se
// libera ni se modifica; los cambios pasan por set_mark() / set_status().
struct Activity {
    uint32_t id;
    uint32_t amount;            // per student, in Aureos
    int64_t created_at;         // Unix seconds
    int64_t closed_at;          // 0 while active
    uint32_t count;             // participants in use
    uint16_t duration_minutes;  // 0: no time limit
    uint16_t subject_id;        // id estable de la asignatura de Evaluacion (0: sin liga, actividad vieja)
    uint16_t number;            // numero de la actividad dentro de su asignatura (0: desconocido)
    Kind kind;
    Status status;
    uint8_t field;      // campo formativo: numero 1-based de activity_fields (0: ninguno)
    uint8_t trimester;  // 1..3 (0: sin trimestre)
    uint16_t rubric_id; // id fijo del rubro en su asignatura (0: sin rubro; si ya no existe, tambien)
    char name[NAME_BYTES];
    Participant *participants;  // `count` elementos
};

// Lee los archivos una vez. false mientras el almacenamiento no esta listo o falta memoria.
bool load();
// Archivos que existen pero no se pueden leer o no son validos. Nunca se sobrescriben.
uint16_t damaged_count();
// Los numeros de archivo van de 0 a slot_count() - 1; algunos pueden estar vacios.
uint16_t slot_count();
const Activity *slot(uint16_t index);  // nullptr when empty or damaged
int find(uint32_t id);                 // slot index, or -1

// Crea una actividad nueva en el primer numero de archivo libre. `head` trae los datos (sin
// `id`: se le asigna uno nuevo) y `student_ids` los `count` alumnos (sin repetir, distintos de 0).
// Devuelve el numero de archivo o -1 (nada queda guardado).
int create(const Activity &head, const uint16_t *student_ids, uint32_t count);
// Cambia la marca de un alumno. Si falla, la version guardada (y la de la cache) no cambia.
bool set_mark(uint16_t index, uint32_t person, Mark mark, uint64_t movement_id);
bool set_status(uint16_t index, Status status, int64_t closed_at);
// Liga la actividad con una asignatura, trimestre (1..3, 0 = ninguno) e id de rubro (0 = ninguno). No mueve dinero.
bool set_link(uint16_t index, uint16_t subject_id, uint8_t trimester, uint16_t rubric_id);
// Deletes a closed activity without unconfirmed movements. Money movements stay in the
// account histories.
bool erase(uint16_t index);
uint32_t next_id();  // never repeats, also after erase()

}  // namespace activity_store
