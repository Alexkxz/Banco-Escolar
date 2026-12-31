#pragma once

// TEMPORAL (bloque 1, 2026-12-31): borrar las actividades de prueba y copiar el respaldo a la PC.
// Quitar este archivo, su .cpp y la llamada en terminal_capture.cpp despues del borrado.
//   ACT COUNT             cuenta las actividades (solo lectura)
//   ACT PURGE <n>         borra las <n> actividades; se puede repetir si se corta la luz
//   BACKUP DUMP <nombre>  envia un respaldo de la microSD en base64 (solo lectura)
bool activity_purge_command(const char *line);  // true si la linea era para estos comandos
