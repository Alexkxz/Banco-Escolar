#include "teacher_notices.h"

#include <stdio.h>
#include <time.h>

#include "../time/time_manager.h"

namespace teacher_notices {
namespace {

banco_ui::TeacherNotice s_items[notice_log::MAX_NOTICES];
char s_when[notice_log::MAX_NOTICES][20];
char s_detail[notice_log::MAX_NOTICES][64];
banco_ui::TeacherHomeNotices s_view;

uint32_t now_seconds()
{
    return time_manager.isSynchronized() ? static_cast<uint32_t>(time(nullptr)) : 0;
}

void describe(notice_log::Type type, const char *&title, const char *&detail)
{
    switch (type) {
    case notice_log::Type::TEACHER_LOCKOUT:
        title = "Clave del maestro incorrecta"; detail = "3 intentos; se bloque\xC3\xB3 30 s"; break;
    case notice_log::Type::UNKNOWN_CARD:
        title = "Tarjeta no registrada"; detail = "Alguien acerc\xC3\xB3 una tarjeta sin vincular"; break;
    case notice_log::Type::STUDENTS_UNAVAILABLE:
        title = "No se pudieron leer los alumnos"; detail = "Revisa la microSD"; break;
    case notice_log::Type::WIFI_LOST:
        title = "Se perdi\xC3\xB3 el Wi-Fi"; detail = "Revisa la red en Configuraci\xC3\xB3n"; break;
    case notice_log::Type::ACTIVITY_TIME_OVER:
        title = "Termin\xC3\xB3 el tiempo de una actividad"; detail = "Rev\xC3\xADsala en Actividades"; break;
    case notice_log::Type::SD_PROBLEM:
        title = "La microSD dej\xC3\xB3 de responder"; detail = "Se guarda directo en la memoria interna"; break;
    case notice_log::Type::SD_RECOVERED:
        title = "La microSD volvi\xC3\xB3 a funcionar"; detail = "Se reconect\xC3\xB3 y se puso al d\xC3\xADa"; break;
    case notice_log::Type::BACKUP_DAILY_OK:
        title = "Respaldo diario hecho"; detail = "Guardado y verificado en la microSD"; break;
    case notice_log::Type::BACKUP_DAILY_FAILED:
        title = "Fall\xC3\xB3 el respaldo diario"; detail = "Revisa la microSD y la hora"; break;
    case notice_log::Type::BACKUP_WEEKLY_OK:
        title = "Respaldo semanal hecho"; detail = "Configuraci\xC3\xB3n guardada y verificada"; break;
    case notice_log::Type::BACKUP_WEEKLY_FAILED:
        title = "Fall\xC3\xB3 el respaldo semanal"; detail = "Revisa la microSD y la hora"; break;
    case notice_log::Type::HISTORY_REBUILT:
        title = "Copia del historial reparada"; detail = "Estaba da\xC3\xB1" "ada; se rehizo desde la memoria"; break;
    case notice_log::Type::JOURNAL_RECOVERED:
        title = "Movimiento recuperado"; detail = "Se recuper\xC3\xB3 tras un corte o reinicio"; break;
    case notice_log::Type::JOURNAL_DAMAGED:
        title = "Diario de movimientos da\xC3\xB1" "ado"; detail = "Una l\xC3\xADnea no se pudo leer; hay copia"; break;
    case notice_log::Type::DATA_RESET:
        title = "Datos borrados"; detail = "Se hizo un restablecimiento"; break;
    case notice_log::Type::STORAGE_FAULT:
        title = "Memoria interna con error"; detail = "No se guardan movimientos; avisa a soporte"; break;
    default:
        title = "Hora sin sincronizar"; detail = "No se pueden registrar movimientos"; break;
    }
}

void age_text(uint32_t when, uint32_t now, char *out, size_t size)
{
    if (when == 0) { snprintf(out, size, "sin hora"); return; }
    if (now == 0 || now < when) { snprintf(out, size, "antes"); return; }
    if (now - when < 60) { snprintf(out, size, "ahora"); return; }
    if (now - when < 3600) { snprintf(out, size, "hace %u min", static_cast<unsigned>((now - when) / 60)); return; }
    // Más de una hora: la hora real del aviso ("hoy 10:35", "ayer 18:02", "20 dic 09:15").
    static const char *const MONTHS[] = {"ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic"};
    time_t when_t = static_cast<time_t>(when), now_t = static_cast<time_t>(now);
    struct tm when_tm = {}, now_tm = {};
    localtime_r(&when_t, &when_tm);
    localtime_r(&now_t, &now_tm);
    const int day_diff = (now_tm.tm_year - when_tm.tm_year) * 366 + (now_tm.tm_yday - when_tm.tm_yday);
    if (day_diff == 0) snprintf(out, size, "hoy %02d:%02d", when_tm.tm_hour, when_tm.tm_min);
    else if (day_diff == 1) snprintf(out, size, "ayer %02d:%02d", when_tm.tm_hour, when_tm.tm_min);
    else snprintf(out, size, "%d %s %02d:%02d", when_tm.tm_mday, MONTHS[when_tm.tm_mon % 12], when_tm.tm_hour, when_tm.tm_min);
}

void mark_read(void *) { notice_log::mark_all_read(); }

}  // namespace

void add(notice_log::Type type) { notice_log::add(type, now_seconds()); }

const banco_ui::TeacherHomeNotices *list()
{
    const uint32_t now = now_seconds();
    const uint8_t count = notice_log::count();
    for (uint8_t i = 0; i < count; ++i) {
        const notice_log::Notice *notice = notice_log::at(i);
        const char *title = "";
        const char *detail = "";
        describe(static_cast<notice_log::Type>(notice->type), title, detail);
        if (notice->repeats > 1)
            snprintf(s_detail[i], sizeof(s_detail[i]), "%s (%u veces)", detail, static_cast<unsigned>(notice->repeats));
        else
            snprintf(s_detail[i], sizeof(s_detail[i]), "%s", detail);
        age_text(notice->when, now, s_when[i], sizeof(s_when[i]));
        s_items[i] = {title, s_detail[i], s_when[i]};
    }
    s_view = {s_items, count, notice_log::unread(), mark_read, nullptr};
    return &s_view;
}

}  // namespace teacher_notices
