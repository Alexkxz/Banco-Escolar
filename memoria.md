# memoria.md: tablero de control del proyecto Banco Escolar

Para cualquier chat o agente (Claude Code, Codex u otro). Léelo **antes de tocar nada**. Sirve para saber en qué quedó cada línea de trabajo sin releer todo el código, y para no romper lo que otro chat dejó a medias. Si algo aquí contradice el código, manda el código: verifica y corrige este archivo.

## Cómo usar y mantener este archivo

**Reglas de memoria (2026-12-30):**
1. **Al empezar, lee `memoria.md`. NO leas `bitacora.md`: solo búscalo por palabras** (`grep`). Allí están la bitácora, las áreas cerradas (2 y 10) y el texto íntegro original de lo que aquí se resumió.
2. **Al cerrar un bloque, actualiza el estado de tu área reemplazando lo viejo, no agregando debajo** (`Estado`, `Decisiones`, `Pendiente`, `Cuidado`). Cada área ≤ 2 KB; ÁREA 1, ÁREA 3 y «Cruces entre áreas» ≤ 4 KB. Avisa al usuario («Cierro el bloque X»).
3. **En `bitacora.md`, máximo 2 líneas por bloque** (fecha, herramienta, qué cambió y qué quedó sin validar). Lo viejo que sale de un área se mueve a `bitacora.md`.
4. **Si `memoria.md` pasa de 25 KB, avisa al usuario** para resumirlo. Si dudas si algo sigue vigente, pregunta.
5. **Si dos chats trabajan a la vez, cada uno edita solo su área y la vuelve a leer justo antes de escribir.** No reescribas áreas ajenas; si tu cambio afecta a otra, anótalo en «Cruces entre áreas» o en su `Cuidado`.

**Siguen vigentes:**
6. Trabaja por etapas o bloques definidos con el usuario (qué incluye, qué NO y cómo se sabe que terminó). Si llevas mucho sin actualizar este archivo, pregunta: «¿Deseas actualizar la memoria?».
7. Separa siempre **compilado** (BUILD), **cargado a la placa** y **validado físicamente**; lo no comprobado se marca `SIN VALIDAR`. Si algo queda inconcluso, anota en `Pendiente` el siguiente paso concreto.
8. Nunca guardes contraseñas, tokens, UIDs ni datos personales de alumnos. No inventes pines ni resultados.

## Reglas globales (resumen; el detalle está en `AGENTS.md`)

- **Upload/Upload and Monitor solo con autorización explícita del usuario, cada vez.** Antes: BUILD y reporte de RAM, Flash y warnings.
- No cambiar GT911/I²C0, RGB/PSRAM/buffers ni pines para ocultar warnings.
- Mantener desactivados `STORAGE_SELF_TEST`, `STORAGE_ALLOW_ONE_TIME_FORMAT` y los tests de rendimiento. No formatear la microSD ni LittleFS.
- El PN532 va por UART2/HSU (`Serial0`, GPIO43/44, `PN532_ENABLED=true`). No pasarlo a I²C ni reutilizar esos pines sin fase autorizada.
- La tarjeta NFC solo identifica. Saldo e historial nunca van en ella. `student_id` es la identidad.
- Cada cambio de Áureos genera un movimiento trazable y se guarda junto al saldo.
- No implementar fases posteriores por adelantado. No hacer commit ni push sin que el usuario lo pida.
- Cerrar los procesos y puertos propios al terminar y comprobarlo.

## Mapa rápido del repositorio

| Qué | Dónde |
|---|---|
| Firmware real: UI, pantallas, arranque, timers | `src/main.cpp` (~7000 líneas, estilos en línea) |
| Pantallas del maestro y del sistema (antes «maqueta»; el modo seguro ya se eliminó) | `src/ui/{auth,shared,system,teacher}/` |
| Fuentes (con acentos) | `src/fonts/banco_escolar_font_16.c` y `_26.c`; declaradas en `lib/lv_conf.h` |
| Cuentas, movimientos, journal (LittleFS) | `src/storage/storage_manager.*`, `bank_littlefs.*` |
| Actividades y cobros | `src/activity_*.{h,cpp}`, `src/storage/activity_*_storage_manager.*` |
| microSD (API FAT, driver CS externo) | `src/storage/sd_manager.*`, `sd_diskio_external_cs.cpp` |
| Pruebas de la microSD por serie (`SD DIAG ...`) | `src/diagnostics/sd_file_test.cpp` (ÁREA 3) |
| Captura de pantalla por USB/serie (DIAG.1) y parser de comandos serie | `src/diagnostics/terminal_capture.*`, `diag_capture_protocol.h`, `docs/TERMINAL_DIAG1_CAPTURAS.md` (ÁREA 9) |
| Wi-Fi, NTP | `src/network/wifi_manager.*`, `src/time/` |
| Servidor HTTP de prueba (microSD, solo lectura) | `src/network/panel_http_server.*`, `tools/web/` |
| OTA | `src/network/ota_*`, `docs/OTA_3A_PREPARACION_SEGURIDAD.md` |
| Panel Maestro PWA (demo) | `panel-maestro/` (React/Vite), `docs/PANEL_MAESTRO_*.md` |
| Skill y referencias técnicas | `.agents/skills/banco-escolar/` |
| Estado histórico y handoff | `docs/CHAT_HANDOFF.md`, `docs/FUTURE_ARCHITECTURE.md` |
| Fotos de la terminal (del usuario, giradas 90°) | `capturas_terminal/` |

## Cruces entre áreas (lo que más rompe cosas)

- **Táctil sin interrupción:** el firmware se compila con `BANCO_TOUCH_NO_INT` (GPIO4 sin interrupción); con ella la placa entraba en ciclo de reinicios. No quitar la bandera sin investigar.
- **Memoria interna justa:** ~75 KB de heap libre tras mover el pool LVGL a PSRAM (antes ~8.4 KB); no añadir búferes estáticos grandes y volver a medir tras cada carga grande.
- **GPIO43/44:** NFC (`Serial0`) y el chip CH343 los comparten; con el NFC activo, logs y comandos van por el USB nativo.
- **I²C0 compartido:** touch (GT911) y expansor CH422G (CS de la microSD y USB_SEL). Tocar uno puede afectar al otro.
- **Parser serie (ÁREAS 3 y 9):** `terminal_capture.cpp` despacha `SD DIAG`, `BACKUP` y `STORAGE` y rechaza si DIAG.1 no está en `IDLE`; cualquier cambio de parser, protocolo o puerto afecta a ambas y al NFC.
- **Hora:** sin Wi-Fi no hay NTP y el firmware rechaza movimientos; Wi-Fi/Hora condiciona a Cuentas y a los respaldos.
- **Respaldos (ÁREA 3):** cubren cuentas, movimientos, `tact_NN.bin`, `evaluacion/`, tabla NFC y claves; restaurar no existe. Si Diseño cambia el formato o la ruta de `evaluacion/` o de `tact_NN.bin`, avisa al ÁREA 3.
- **Tarjetas y claves (ÁREAS 3 y 5):** viven SOLO en NVS (`banco_cards`, clave `links`; `banco_acc`, claves `t_card` y `s<n>`): hash HMAC-SHA256 con sal de 16 bytes y 2000 rondas, nunca el UID; la tabla ocupa ~2.1 KB (64 entradas). Al respaldar, copiar los bytes tal cual (sal incluida) sin imprimirlos ni versionarlos (repositorio público) y restaurar tabla y sal juntas: otra sal invalida los hashes. Falta una API exportar/importar en `card_registry` (ÁREA 5, cuando ÁREA 3 decida el formato).
- **Panel (ÁREA 6):** `evaluacion/indice.json` (`{"v":1,"sig":N,"asig":[ids]}`) conserva los ids de asignaturas ilegibles y no baja `sig`; el Panel (`panel-maestro/src/evaluation/catalog.ts`) debe respetarlo. `roster_store.*` es de Diseño: pedir permiso antes de tocarlo. Formato de intercambio: `docs/INTERCAMBIO_DATOS_ACADEMICOS.md`.
- **Teclado compartido** (`src/ui/shared/text_keyboard.cpp`): lo usan alumnos, contraseñas, nombres, rubros y campos; un cambio afecta a todos.
- **UI y datos:** no meter lógica de backend ni almacenamiento en widgets LVGL; conservar callbacks y navegación.
- **Datos reales:** ningún dato personal de alumnos, UID ni contraseña en este archivo ni en documentos.

## ÁREA 1 · Diseño (firmware real `src/main.cpp` + pantallas `src/ui/`; incluye la antigua ÁREA 2)

**Estado (2026-12-30; el chat de Diseño está en PAUSA):** rediseño integrado en el firmware normal (alumno, maestro, Transferir, Configuración, Respaldos, Evaluación, Actividades, marca eduKdata). El modo seguro (maqueta) se eliminó el 2026-12-26: todo se prueba en el firmware normal (copia en `%LOCALAPPDATA%\BancoEscolar-respaldo-modo-seguro-20261226\`). En la placa: ELF `fa7b04075`. Bloque en curso: «actividades sin límite» (almacén v2 de `tact_NN.bin`: encabezado + 16 B por alumno, tope 255 alumnos), cargado, SIN PROBAR. Validado: acceso con tarjeta, Transferir, Finanzas, Modificar datos, hora y zona, tema, cierre por inactividad (aviso 10 s, cierre 15 s), primera clave por tarjeta y estado real de la microSD.
**Servicios y formatos propios:** claves por alumno (`access_control::{has,set,verify,clear}_student_code`; NVS `banco_acc`, clave `s<n>`, HMAC-SHA256 2000 rondas, solo hash; «Restablecer clave» pide la del maestro; eliminar alumno borra la suya); campos formativos `activity_fields` (NVS `banco_fld`: `n` y `f0..fN`, máx. 40, solo crece); Evaluación en `banco_escolar/evaluacion/` (`indice.json`, `asig_<id>.json`); horarios de respaldo en NVS `banco_bkp`; fotos JPEG 128x128 en la SD (`avatar_load`, 32 KB por foto en PSRAM).
**Decisiones vigentes del usuario:** el alumno NO registra entradas ni salidas, solo el maestro; Transferir lo autoriza quien envía; clave de 8 dígitos por alumno; NO debe existir límite de alumnos ni de actividades; número de actividad por asignatura reutilizable (siguiente = mayor + 1); editar actividad: nombre y tiempo siempre, monto y alumnos solo si nadie ha cobrado, asignatura y número no cambian; el campo formativo sale de la asignatura; el alumno verá las actividades donde está incluido (entregada o pendiente); el parpadeo al guardar se deja como está (la flash apaga la lectura de PSRAM; la SD no parpadea).
**Pendiente:** (1) probar en la placa, una por una: actividades v2 (abrir una vieja, pagar, crear, reiniciar); pantalla de carga nueva (con red guardada espera Wi-Fi 25 s y hora 15 s; antes NO esperaba: por probar con el arranque nuevo); teclado nuevo; selector de icono de asignatura (lotes 7 y 8 integrados, SIN VALIDAR); trimestres y vínculo de rubros; claves por alumno (3 fallos bloquean, tarjeta con clave entra directo); Restablecer clave (botones que chocan: reacomodar); Transferir con corte de luz; cambio y baja de alumno; red oculta; campanita; Respaldos. (2) El asistente de actividad no pregunta trimestre ni rubro (se guardan en 0). (3) «Mis actividades» (menú del alumno), «Actividades por alumno» (maestro), editar actividades y campo formativo en la lista. (4) Transferencias con nombre corto del alumno (hoy «Transferencia enviada (tN)» en `student_transfer.cpp`). (5) Decidir el bloqueo tras 3 claves (hoy GENERAL: un alumno bloquea a todos, también al maestro) y una regla contra claves fáciles. (6) Anotar los cambios de la terminal en el registro de eventos (ÁREA 6). (7) Revisión de F4: leer archivos completos de movimientos y cuentas será lento con miles; `activity_store::load()` marca dañada una actividad ante un fallo pasajero; un rechazo transitorio en «Dar a varios» detiene a los demás. (8) Tearing al deslizar y parpadeo al guardar: fases aparte con autorización.
**Antes de cargar:** recompilar todo junto, BUILD y pruebas de contrato (incluida `test/test_student_access_contract.py`), `tools/diag1/diag1_escuchar.py --detener`, preguntar «¿Cargo este firmware a la placa por COM4?» y después copiar el ELF a `.pio/programas_cargados/`.
**Cuidado:** no tocar GT911/I²C0 ni RGB/PSRAM/buffers; fuentes `banco_escolar_font_16/26/32` (Montserrat no tiene acentos); memoria interna justa; `roster::MAX_STUDENTS` = 40 y el número de alumno de 1 byte son de ÁREAS 3/6; al cambiar Evaluación NO tocar la lógica de dinero, `struct Activity`, `tact_NN.bin` ni Alumnos, Finanzas, NFC y Modificar datos; diseño acordado en `docs/DISENO_UI.md`.

## ÁREA 2 · CERRADA (fusionada en ÁREA 1, 2026-12-18). Historial en `bitacora.md` (solo buscar palabras, no leerlo).

## ÁREA 3 · Almacenamiento (LittleFS + microSD)

**Estado:** LittleFS validado (cuentas, movimientos, journal): `/data/accounts.ndjson`, `movements.ndjson`, `activities.ndjson`, `activity_claims.ndjson`, `pending_transaction.json`, `tact_NN.bin`, `xfer.bin`. Particiones: app 6.25 MB, LittleFS 3.375 MB (el código exige offset 0xC90000 y tamaño 0x360000), NVS 20 KB. microSD SDHC FAT32 a 10 MHz (`SD_SPI_FREQUENCY_HZ`, `sd_manager.cpp:32`; ~640 KB/s, CRC PASS de 1 a 8 MiB, también con Wi-Fi; 20 MHz no probado; volver = 4000000; si cambia la tarjeta repetir `SD DIAG STEP`). Mapa de la SD: `banco_escolar/` (alumnos, fotos, `evaluacion/`), `respaldos/`, `Imagenes/`, `panel-maestro/` (113 MB; bastan ~3.2 MB de `package-sd`), `historial/` (aún no existe). Herramientas: `SD DIAG INFO|LIST|TEST|FILE|STEP [WIFI]`; `SD PUSH` (`python tools/storage/sd_push.py [--port COM4] [carpeta]`: solo rutas bajo `banco_escolar/`, ≤64 caracteres, ≤256 KB por archivo, cerrar antes el monitor serie); `avatar_load` (`src/media/avatar_image.*`: JPEG ≤64 KiB, ≤256x256, `LV_USE_SJPG 1`). Saldos en caché RAM (leer un saldo 89 a 4 ms). Recuperación de la SD (`recoverIfFailed`) y reintento de montaje al encender (`remount()`, cada 5 s, máx. 12): SIN VALIDAR, el fallo no se repitió.
**Respaldo diario** `backup_manager.*`: `respaldos/datos_AAAA-MM-DD.respaldo` (`.bak`/`.tmp` están reservados por `SDManager`), formato `BANCOBK1\n` + secciones `#FILE <nombre> <bytes> <crc32>` + `#END <crc32>`; últimos 14, solo con hora (año ≥ 2020), tope de seguridad 4 MB; incluye cuentas, movimientos, `tact_*.bin`, `evaluacion/` y `tarjetas_nfc.txt` (NVS `banco_cards` y `banco_acc`: hashes de tarjetas y claves). Comandos `BACKUP NOW|LIST|VERIFY`. La versión ampliada está COMPILADA, SIN CARGAR y SIN VALIDAR. **Restaurar NO existe** (decisión del usuario: recuperación a mano).
**Decisiones del usuario:** datos diarios con 14 conservados; configuración en archivo aparte semanal que SÍ incluye contraseñas de Wi-Fi (nunca imprimirlas ni anotarlas); NO debe existir límite de alumnos ni de actividades; los datos reales actuales son de PRUEBA y al final se hace un reseteo (avisar alumno y monto antes de cada movimiento de prueba); historial consultable solo del mes en curso; reposo de 30 s antes de pasar de SD a flash; compactar cuentas a 64 KB.
**Pendiente:** plan por etapas en `docs/PLAN_ALMACENAMIENTO.md` (siguiente: etapa 2, espejo del historial en `historial/AAAA-MM.ndjson`; después guardar primero en la SD y pasar a flash en reposo, lo que evita el parpadeo); disparo automático del respaldo por horario y respaldo semanal de configuración; causa del timeout I²C del CH422G al arrancar; `cs_error` fijo tras un fallo; `SD DIAG TEST` sin `DiagnosticLease`; extracción en caliente, tarjeta llena y rendimiento real sin probar; mover datos voluminosos a la SD.
**Cuidado:** no tocar GT911/I²C0 ni el driver de CS externo sin evidencia; no formatear; quien escriba `accounts.ndjson` debe llamar `invalidateAccountCache()`; DESCARTADO: omitir la escritura I²C del CH422G sin cambios (la SD dejó de montar); los respaldos guardan solo hashes de claves y tarjetas; no copiar `datos_sd/` a la SD.

## ÁREA 4 · Wi-Fi y hora

**Estado:** hasta 8 perfiles en NVS (`banco_wifi`), rotación automática, olvidar una o todas y corregir clave; clasifica fallos (`WRONG_PASSWORD`, `NO_SIGNAL`, `OTHER`). Validado por el usuario: clave errónea muestra el mensaje y red apagada reconecta sola. NTP sincroniza al conectar. Entradas inválidas de NVS se omiten y se compacta (sin probar con NVS corrupta). La pantalla de Wi-Fi es del ÁREA 1.
**Pendiente:** probar «Sin señal» y la red guardada rechazada que pide clave al tocarla; las caídas de Wi-Fi durante `SD DIAG STEP WIFI` (hilo principal ocupado) no tienen causa comprobada; lista llena (8) solo avisa; `isSynchronized()` baja un momento al reconectar.
**Cuidado:** sin hora los movimientos se rechazan (`STORAGE_TIME_UNSYNCED`); nunca imprimir ni documentar contraseñas; `wifi_credentials.h` está versionado y debe quedar vacío.

## ÁREA 5 · NFC (PN532)

**Estado (2026-12-18, validado por el usuario):** PN532 por UART2/HSU (`Serial0`, GPIO43/44, 115200). Funcionan acceso con tarjeta (alumno y maestro), «Verificando tarjeta», Transferir «Con tarjeta», rechazo de tarjeta no registrada y aviso de lector desconectado. Vínculos en NVS `banco_cards`: hash salado (HMAC-SHA256) del UID, máximo 64, una tarjeta por alumno; la del maestro en `banco_acc` (`t_card`). El respaldo diario ya incluye la tabla (ÁREA 3).
**Pendiente:** «Desvincular» sin eliminar al alumno: POR DECIDIR; sin probar: tarjeta ya usada por otro alumno, tarjeta del maestro intentando vincularse a un alumno y tabla llena; falta API exportar/importar en `card_registry` si se restaura; elección del diseño físico de tarjetas (ÁREA 11).
**Cuidado:** no pasar el PN532 a I²C ni reutilizar GPIO43/44; logs por USB nativo; la tarjeta solo identifica; el UID del maestro está en `uid_maestro.local` (ignorado por git, repositorio público); no inventar ni imprimir UIDs.

## ÁREA 6 · Panel Maestro, API y sincronización (incluye los datos de alumnos, ÁREA 10 cerrada)

**Estado (2026-12-30):** Panel `panel-maestro/` (React/Vite) con 13 alumnos reales, cuentas en 0, sin movimientos ni actividades; datos del Excel en `src/data/escuela.local.json` (ignorado por git; el Excel ya no se usa, la terminal es la fuente). 112/112 pruebas (`--testTimeout=30000`) y BUILD bien. Tiene marca eduKdata, Evaluación (trimestres, rubros, calificaciones automáticas, pestaña Asignaturas), Asistencia, Avance y «Comparar con la tarjeta» (intercambio por microSD: empareja por nombre, descarga `tarjeta-corregida.zip`). Sincronización por Wi-Fi programada (terminal: Configuración, 2.ª página, «Sincronizar», IP y código; Panel: «Conectar por Wi-Fi»; `/api/sync/`, `network/panel_sync.*`): SIN CARGAR NI PROBAR en la placa. Servidor HTTP de la ESP32 sin validar; `package-sd/` sin regenerar; sin login; HTTP sin cifrar.
**Decisiones del usuario:** primero el Panel en la PC con intercambio por microSD, después Wi-Fi, internet solo como respaldo; formato = registro de cambios de solo-agregar (`docs/INTERCAMBIO_DATOS_ACADEMICOS.md`); el 2.º y 3.er trimestre del Excel son del ciclo pasado; comprensión 0,0,0 se muestra «Sin datos» y cuenta como cero; NO copiar `banco_escolar/*.json` ni `datos_sd/` a la microSD (pisan lo capturado en la terminal).
**Pendiente:** con la terminal: cargar firmware (con autorización), copiar `banco_escolar/` a la PC y probar la sincronización (memoria libre, parpadeo, nombres); guardar los datos del Panel en un archivo de la PC (hoy viven en el navegador); decidir si Calificaciones pasa a asignaturas como la terminal; columnas de Matemáticas; la terminal debe anotar sus cambios en el registro (`origin: TERMINAL`, ÁREA 1); confirmar denominador de comprensión (supuesto 3); saldos y movimientos aún no se sincronizan; commit cuando el usuario lo pida.
**Cuidado:** movimientos con `synced=false`; no inventar protocolo; sin datos personales en documentos.

## ÁREA 7 · OTA

**Estado:** compilado con `BANCO_OTA_ENABLED=0`; solo preparación (`ota_manager`, `docs/OTA_3A_PREPARACION_SEGURIDAD.md`), sin validar. **Pendiente:** todo; no avanzar sin fase autorizada (exige el Panel conectado).

## ÁREA 8 · Documentación, herramientas y entorno

**Estado:** documentación alineada con el código el 2026-12-09; hoy está atrasada en la parte de UI (`references/ui.md`, `references/roadmap.md` línea 92 y `docs/DISENO_UI.md` aún hablan del modo seguro). **Pendiente:** reflejar los cambios de arquitectura en `references/`; commit cuando el usuario lo pida.

## ÁREA 9 · Diagnóstico y captura de pantalla por USB/serie (DIAG.1)

**Estado (2026-12-26):** la captura por USB nativo (COM4) funciona en el firmware normal: se mantiene presionada la franja de fecha y hora (dice «Enviando foto...»); compresión RLE (768,000 a ~100 KB, ~1.2-3 s); ráfaga con `tools/diag1/diag1_rafaga.py --cuadros N` (~1.4 s por cuadro, hojas de 6 en `capturas_terminal/historial/`). Commits `79a537f`, `cffe9ba`, `06b5a4f`. Uso: abrir `capturas_terminal/ESCUCHAR_CAPTURAS.bat`; desde el chat, `diag1_escuchar.py --detener`, luego `diag1_receiver.py --port COM4 --mode request --baud 460800 --timeout 60 --output capturas_terminal` y reabrir el `.bat`.
**Pendiente (necesita aprobación):** enviar solo las zonas que cambian; sin validar: cable desconectado a mitad, «Foto» sin escucha y abandono a los 5 s; la lentitud de ~62 s medida antes no se explicó; limpiar textos de «modo seguro» (`ui_theme.cpp`, `evaluation_demo.h`, `configuration_preview_screen.cpp`, `lv_conf.h`: ÁREA 1; documentación: ÁREA 8).
**Cuidado:** `terminal_capture.cpp` también despacha `SD DIAG`, `BACKUP` y `STORAGE` (ÁREA 3) y rechaza si DIAG.1 no está en `IDLE`; con NFC activo (GPIO43/44) logs y captura van por USB nativo; no tocar GT911/I²C0 ni RGB/PSRAM; los COM cambian (`pio device list`).

## ÁREA 10 · CERRADA (pasada al ÁREA 6, 2026-12-27). Historial en `bitacora.md` (solo buscar palabras, no leerlo).

## ÁREA 11 · Arte (iconos e imágenes para Diseño)

**Responsable:** Codex (desde 2026-12-15). Genera los iconos e imágenes que pide Diseño, en lotes `arte/lote_NN/` (PNG RGBA con catálogo, manifiesto y prompts); Diseño los integra con `tools/art/png_a_lvgl.py` y `add_badge_mark` (`ui_theme.cpp`).
**Estado:** Lotes 1 a 8 entregados (el 8 son 16 iconos blancos de asignatura). Diseño integró los lotes 1 a 8 y la marca eduKdata (lotes 7 y 8 = selector de icono de asignatura, SIN VALIDAR en placa). Tarjetas NFC de alumno y de maestro (`arte/tarjetas-nfc*/`, escala CR80): falta que el usuario elija y mida una tarjeta física.
**Pendiente:** aprobación y validación de lo integrado; los pedidos nuevos de Diseño se anotan aquí.
**Cuidado:** Diseño NO dibuja imágenes nuevas: las pide a Arte aquí y avisa al usuario; un recurso generado no está integrado ni validado; `arte/*/originales/` fuera de git; cuidar los límites de memoria.

## Procedimientos útiles (Windows)

- **Capturas:** tras cada ronda, pasar las capturas a hojas de 6 en `capturas_terminal/historial/`, revisarlas y borrar las sueltas; solo las hojas se conservan.
- `pio` no está en el PATH: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" ...`. BUILD: `pio run -e esp32-s3-devkitc-1`. **No lanzar dos compilaciones a la vez** (se bloquea `.pio`).
- Dos USB-C: **UART** (CH343) y **USB nativo** (VID 303A:1001, COM4 la última vez); los COM cambian (`pio device list`). Abrir el puerto reinicia la placa (~14 s). Diagnóstico por serie a 460800, terminador LF: `SD DIAG INFO | LIST | TEST | STEP`, `BACKUP NOW | LIST | VERIFY`, `STORAGE INFO`.
- Pruebas de contrato (no prueban hardware): `tools/storage/check_sd_external_cs.py`, `tools/storage/test_sd_*.py`, `tools/web/test_panel_http_contract.py`, `test/test_*_contract.py`.

## Bitácora
Está en `bitacora.md` (no leerlo; solo buscar palabras). Máximo 2 líneas por bloque.
