# Plan de almacenamiento de cuentas y movimientos

Autor: chat «almacenamiento» (ÁREA 3 de `memoria.md`). Fecha: 2026-12-20. Estado: **plan aprobado como dirección por el usuario; ninguna etapa implementada todavía**.

## 1. Objetivo

Que la terminal siga rápida y estable cuando haya muchas más cuentas y movimientos, y que guardar un movimiento **no haga parpadear la pantalla**.

Idea del usuario: la microSD guarda **todo el historial**; la memoria interna (flash) guarda **solo lo reciente y lo crítico**; la transferencia entre ambas se hace cuando la terminal está en el menú principal, sin uso.

## 2. Qué se midió (2026-12-20, placa real, datos SINTÉTICOS parecidos a los reales)

Comando `STORAGE BENCH` (`src/diagnostics/storage_bench.cpp`). Las líneas de prueba imitan el formato real (cuentas ~68 B, movimientos ~190 B).

| Líneas en el archivo | Leer saldo de un alumno, HOY (flash, byte a byte) | Flash por bloques | SD por bloques |
|---|---|---|---|
| 200 (cuentas 13 KB) | 277 ms | 35 ms | 100 ms |
| 1,000 (67 KB) | 1,339 ms | 111 ms | 478 ms |
| 3,000 (205 KB) | 4,870 ms | 282 ms | 1,424 ms |

| Líneas | Últimos movimientos HOY (flash, recorre todo) | SD, solo el final (4 KB) |
|---|---|---|
| 200 | 687 ms | 43 ms |
| 1,000 | 3,412 ms | 40 ms |
| 3,000 | 10,216 ms | 40 ms |

| Líneas | Guardar 1 movimiento HOY (5 operaciones de flash + leer saldo) | Guardar en SD (1 agregado) |
|---|---|---|
| 200 | 500 ms (223 + 277) | 18 ms |
| 1,000 | 1,576 ms (237 + 1,339) | 18 ms |
| 3,000 | 5,133 ms (263 + 4,870) | 19 ms |

Otros: `usedBytes()` de LittleFS 15 ms (se llama 2 veces por movimiento). Escrituras en SD de 512 B a 16 KiB: 62 a 120 ms; **no parpadean** (confirmado por el usuario con `SD DIAG PROBE`). Velocidad de la SD: ~640 KB/s a 10 MHz.

## 3. Hallazgos del código (`src/storage/storage_manager.cpp`)

1. Escribir **solo agrega** la línea nueva (`FILE_APPEND`); no reescribe archivos. Bien.
2. Cada movimiento hace ~5 operaciones de flash: guardar el siguiente id (NVS), escribir `pending_transaction.json`, agregar al historial, agregar al archivo de cuentas, borrar el archivo pendiente (+ 2 consultas `usedBytes()`). Esas escrituras son las que hacen parpadear la pantalla.
3. `accounts.ndjson` guarda **una línea por movimiento**, no una por alumno. `readLatestAccount()` lo **lee entero, byte a byte** (`file.available()`/`file.read()` + JSON por línea) en cada consulta de saldo y otra vez antes de cada movimiento. Crece sin límite y el tiempo crece lineal: a 3,000 movimientos, 5 s por guardado. **Este es el cuello de botella real, no la escritura ni la velocidad de la SD.**
4. Leer los últimos movimientos (`readMovements`) también recorre el archivo desde el inicio.
5. No se midió el tamaño real de los archivos de la terminal; ver Etapa 0.

## 4. Conclusiones que guían el diseño

- Dejar el reloj SPI en **10 MHz**. El costo de la SD es fijo por operación (abrir, crear, cerrar), no por velocidad.
- **Nunca leer archivos completos desde la SD** para consultas: es más lento que la flash (1.4 s a 3,000 líneas). Usar archivos por mes y leer solo el final.
- Los saldos de ~13 alumnos caben en RAM; no hace falta leer ningún archivo para mostrarlos.
- El dinero es lo más delicado: **nunca depender de que la SD esté presente**; si falta, se guarda directo en flash aunque parpadee.

## 5. Dónde vivirá cada dato (diseño final)

| Dato | Dónde | Notas |
|---|---|---|
| Saldos actuales | RAM (caché) + `accounts.ndjson` en flash | La caché se carga al arrancar y se actualiza tras cada escritura confirmada |
| Movimientos del mes en curso y pendientes de sincronizar | `movements.ndjson` en flash | Ventana = mes en curso (decisión del usuario) |
| Historial completo | SD: `historial/AAAA-MM.ndjson` (solo agrega) | Fuente para pantallas de historial, Panel HTTP y respaldos |
| Journal de movimientos recién hechos | SD: `journal/pendientes.ndjson` | Solo en la Etapa 4 |
| Operación a medias | `pending_transaction.json` en flash | Se conserva (recuperación tras corte) |
| Ajustes pequeños (tema, Wi-Fi, tarjetas NFC, horarios de respaldo) | NVS en flash | Son escrituras raras |
| Respaldos | SD: `respaldos/` | Ver etapa 6 |

## 6. Etapas (cada una: BUILD + reporte + autorización antes de cargar; probar antes de la siguiente)

**Etapa 0 · Medir lo real (solo lectura).** Comando `STORAGE INFO`: tamaño y número de líneas de `accounts/movements/activities/activity_claims`, LittleFS usado/libre, tiempo real de `getStudentAccount`, lo que ocupa la SD. Criterio: números reales anotados en `memoria.md`.

**Etapa 0 · RESULTADO (2026-12-20):** datos reales ~7.6 KB (cuentas 2.6 KB/38 líneas, movimientos 4.9 KB/28 líneas), 1 % de la flash; leer un saldo = 89 ms con solo 38 líneas. La SD falló en 1 de 2 arranques (timeout I²C del CH422G): ver Etapa 1b.

**Etapa 1b · Recuperación automática de la SD (ANTES de las etapas 2 y 4).** Si el selector de CS (CH422G, I²C) falla, no dejar `cs_error` fijo: reintentar tras una pausa y volver a montar (`sd_manager.remount()` ya existe) sin reiniciar; investigar por separado la causa del timeout en el arranque (NFC/Wi-Fi ocupando el bus), sin tocar GT911/I²C0. Criterio: 20 arranques seguidos con la SD montada, o recuperación automática en < 10 s si falla.

**Etapa 1 · Saldos en RAM y lectura por bloques.** (a) `readLatestAccount` lee por bloques en vez de byte a byte; (b) caché de saldos por alumno cargada una vez al arrancar y actualizada solo tras una escritura confirmada; si la caché y el archivo discrepan o hay error de E/S, se cae al escaneo. No cambia lo que se guarda. Criterio: consultar un saldo ≤ 10 ms con cualquier tamaño; guardar un movimiento ≈ 0.25 s fijo (solo las escrituras); saldos idénticos antes y después de reiniciar.

**Etapa 2 · Espejo del historial en la SD.** Nuevo `SDManager::appendLine(path, línea)` con las mismas protecciones (mutex, CS, mantenimiento OTA). Tras confirmar un movimiento en flash, copiarlo a `historial/AAAA-MM.ndjson` (la flash sigue siendo la fuente de verdad). Al arrancar: leer el final del archivo del mes, obtener el último id y copiar los que falten (idempotente por id). Las pantallas de historial y el Panel leen el final del archivo de la SD. Criterio: últimos 20 movimientos ≤ 100 ms; sin duplicados ni huecos de id.

**Etapa 3 · Ventana reciente en la flash.** En reposo, recortar `movements.ndjson` a la ventana reciente reescribiendo con archivo temporal y renombrando. Solo se descartan líneas que ya están en la SD **y** sincronizadas con el Panel. Criterio: la flash nunca pasa del ~50 % de uso por historial; recorte probado con corte de energía simulado.

**Etapa 4 · Guardar primero en la SD (sin parpadeo).** El movimiento se confirma al agregarse a `journal/pendientes.ndjson` (~18 ms); la caché de saldos se actualiza al instante; la copia a la flash se hace en lote cuando la terminal está en el menú principal sin actividad (propuesta: 30 s sin toque). Al arrancar se reproduce el journal contra la flash (idempotente por id). Si la SD falla o no está: guardar directo en flash (con parpadeo). Si se retira la SD con pendientes: vaciar a la flash desde la cola en RAM. Regla: un movimiento está confirmado cuando existe en el journal de la SD **o** en la flash. **Etapa más delicada: solo tras probar 1-3; requiere pruebas de apagón y de SD extraída.**

**Etapa 5 · Compactar cuentas.** En reposo, reescribir `accounts.ndjson` con una línea por alumno cuando pase de un umbral (propuesta: 64 KB) usando archivo temporal + renombrar. Criterio: tamaño acotado; saldos idénticos.

**Etapa 6 · Respaldos (ya hay base).** Ampliar `backup_manager` a: historial de la SD, `banco_escolar/`, tabla de tarjetas NFC (NVS; requiere API de exportar/importar del ÁREA 5), configuraciones semanales (con contraseñas Wi-Fi, decisión del usuario, nunca imprimirlas), planificador según los horarios de la pantalla Desarrollo, y restauración. Ya existen `BACKUP NOW/LIST/VERIFY`.

**Etapa 7 · Pruebas de resiliencia.** Apagón en medio de guardar (reinicio forzado), SD extraída en caliente, SD llena, hora sin sincronizar, 10,000+ movimientos sintéticos, arranque con journal pendiente.

## 7. Riesgos y reversa

- Cada etapa es independiente y reversible: 1 no cambia el formato; 2 solo agrega copias; 3 solo descarta lo ya copiado; 4 se puede desactivar con un interruptor y volver a la escritura directa en flash.
- No tocar GT911/I²C0, RGB/PSRAM ni el driver de CS de la SD (reglas de `AGENTS.md`).
- Las etapas que cambian `StorageManager` o el ciclo principal se coordinan con el ÁREA 1 (un solo chat edita `main.cpp`).
- Reservar un margen: si la RAM interna baja de ~40 KB libres, detenerse y reportar.

## 8. Decisiones del usuario (2026-12-20)

1. **Las consultas de historial son solo del MES en curso.** Por tanto la flash conserva únicamente los movimientos del mes en curso más los pendientes de sincronizar; al cambiar de mes, en reposo, se recortan los del mes anterior (ya copiados en la SD). Los meses anteriores quedan solo en la SD (`historial/AAAA-MM.ndjson`) y se leen de ahí si algún día se piden. (Sustituye a la propuesta de ~500 movimientos/60 días.)
2. **Reposo: 30 segundos en el menú principal** sin actividad antes de pasar lo pendiente de la SD a la flash.
3. Umbral para compactar cuentas: sigue propuesto en 64 KB (pendiente de confirmar; ver la explicación de «compactar» en la conversación: dejar una sola línea por alumno en `accounts.ndjson`).
4. Si la SD falla durante un movimiento: guardar directo en flash aunque parpadee (confirmado).

## 9. Datos de prueba

El usuario autorizó (2026-12-20) usar sus datos actuales (alumnos y saldos reales, anotados aparte por él) como datos de prueba: se pueden modificar y hacer movimientos de prueba. **Al terminar todas las pruebas se hará un reseteo de datos y movimientos** antes del uso real. Antes de cada movimiento de prueba avisar a qué alumno y cuánto.
