#pragma once
#include "lvgl.h"

namespace banco_ui {

// Avatar redondo del alumno para las listas del maestro (Alumnos, Finanzas, Tarjetas NFC).
// Con foto la muestra recortada en circulo; sin foto usa el monito generico del arte.
// Siempre mide `size` x `size`, con el mismo anillo, para que las tres tablas se vean igual.
lv_obj_t *student_avatar_create(lv_obj_t *parent, lv_coord_t size, const lv_img_dsc_t *photo);

} // namespace banco_ui
