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
    default:
        title = "Hora sin sincronizar"; detail = "No se pueden registrar movimientos"; break;
    }
}

void age_text(uint32_t when, uint32_t now, char *out, size_t size)
{
    if (when == 0) snprintf(out, size, "sin hora");
    else if (now == 0 || now < when) snprintf(out, size, "antes");
    else if (now - when < 60) snprintf(out, size, "ahora");
    else if (now - when < 3600) snprintf(out, size, "hace %u min", static_cast<unsigned>((now - when) / 60));
    else if (now - when < 86400) snprintf(out, size, "hace %u h", static_cast<unsigned>((now - when) / 3600));
    else snprintf(out, size, "hace %u d", static_cast<unsigned>((now - when) / 86400));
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
