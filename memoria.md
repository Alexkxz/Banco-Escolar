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
- **Asistencia (ÁREAS 1 y 6, 2026-12-31, sin programar):** manda el modelo del Panel (`schoolDomain.ts`): `PRESENT`/`LATE`/`ABSENT_*`, `punctual_until`, `grace_until` (después de él sigue siendo `LATE`, decidido por el usuario), un registro por alumno/día, `arrival_at` en segundos; sin registro NO es falta; los Áureos se aplican aparte y confirmados. Hoy `/asistencia` es demo (alumnos ficticios) y `/api/sync/` no la incluye. Falta: hora de apertura, origen `TERMINAL` (`ATTENDANCE` ya previsto en `INTERCAMBIO_DATOS_ACADEMICOS.md`), guardado en terminal y respaldo (ÁREA 3).
- **Pide ÁREA 1 → ÁREA 3 (ver `docs/FUNCIONAMIENTO.md`):** guardar y respaldar asistencia (con «hora manual»), permisos y estado/hora de cada actividad; que un corte no repita pagos ni correcciones; definir historial para padres (hoy solo el mes). `tact_*.bin` v3 = id de rubro (mismo tamaño).
- **Pide ÁREA 1 → ÁREA 6:** **urgente (bloque 1):** `catalog.ts` debe conservar `id` de cada rubro y `sig_r` en `asig_<id>.json` (hoy solo escribe `n,p,c,k`). Después: crear actividades hacia la terminal; recibir «La hice» y enviar estados/observaciones (el Panel nunca cambia saldos); asistencia y permisos con alumnos reales; sincronización automática con estado y última hora.
- **Datos reales:** ningún dato personal de alumnos, UID ni contraseña en este archivo ni en documentos.

## ÁREA 1 · Diseño (firmware real `src/main.cpp` + pantallas `src/ui/`; incluye la antigua ÁREA 2)

**Estado (2026-12-31, bloque cerrado por el usuario):** rediseño integrado en el firmware normal (alumno, maestro, Transferir, Configuración, Respaldos, Evaluación, Actividades, marca eduKdata). **En la placa: ELF `ebccbdab7` (commit `33d6a97`)** (`.pio/programas_cargados/`). **Cómo debe funcionar (manda sobre lo demás): `docs/FUNCIONAMIENTO.md`.**
*En la placa, SIN VALIDAR:* actividades sin límite; menú «Alumnos» (tarjetas con foto, alta/editar con vista previa); inicio de 3 botones y «Transferir» directo; rubro fijo por asignatura; eduKdata, teclado, selector de icono, trimestres.
**Lector NFC:** lo desconectó el usuario; no es falla.
**Decisiones del usuario:** lo ya validado no se cambia sin pedirlo; pantallas nuevas se proponen antes; sin límite de alumnos ni actividades; clave de 8 dígitos; «La hice» no paga: paga la revisión; calificación = valores / revisadas × 10; permisos al baño solo se registran; editar actividad: nombre y tiempo siempre, monto y alumnos solo sin cobros.
**Maqueta** (https://claude.ai/artifact/RQKNwarfefVgVzpXCqhfht): su pantalla 6 «pago por toque» quedó OBSOLETA (debe ser «La hice»); asistencia y lote 9 sin programar.
**Orden (un bloque por chat):** 1) id fijo de rubros (coordinar ÁREA 6); 2) probar con el usuario lo cargado; 3) «La hice», revisión, calificación y pago; 4) asistencia; 5) permisos; 6) consulta de padres; 7) reglas visuales y temas. Nada de 3 a 7 programado.
**Bloque 1 (id de rubro), CARGADO 2026-12-31, VALIDADO 2027-01-02:** rubro con `id` fijo y `sig_r` en `asig_<id>.json`; `tact_*.bin` v3 guarda el id; no se vincula sin id guardado; aviso al borrar rubro.
**Borrado de pruebas HECHO (2026-12-31):** 3 actividades borradas, `ACT COUNT` = 0, siguiente id interno 9. Respaldo previo y ELF `4c60d4192` en `Documents/Banco-Escolar-respaldos/`. **Falta:** que el usuario valide, quitar `diagnostics/activity_purge.*` (compilar y cargar con autorización) y commit de memoria y bitácora.
**Validación (2027-01-02), usuario:** PASARON renombrar + reiniciar, numeración desde 1, borrar rubro («Sin rubro»), rubro nuevo vinculado y visible tras reiniciar; saldos sin cambios (no se pagó a nadie). Sin microSD no deja crear actividades (falta la lista de alumnos): el bloqueo de vinculo solo queda probado por contrato. Bloque 1 validado. Distorsión al encender: vista una vez; vigilar.
**Otros pendientes:** editar actividades; `roster::MAX_STUDENTS = 40` (ÁREAS 3/6); clave al transferir desde el menú (decidir); bloqueo por 3 claves es general (decidir); tearing aparte.
**Antes de cargar:** BUILD, contratos, `tools/diag1/diag1_escuchar.py --detener`, preguntar «¿Cargo este firmware a la placa por COM4?», copiar el ELF (solo 3).
**Cuidado:** no tocar GT911/I²C0 ni RGB/PSRAM; fuentes `banco_escolar_font_16/26/32` (sin símbolos LVGL); memoria interna justa; `tact_*.bin` mide 92 + 16 × alumnos B (avisar al ÁREA 3); no tocar dinero sin acordar.

## ÁREA 2 · CERRADA (fusionada en ÁREA 1, 2026-12-18). Historial en `bitacora.md` (solo buscar palabras, no leerlo).

## ÁREA 3 · Almacenamiento (LittleFS + microSD)

**Estado.** *Cargado y validado en la placa (firmware del 22 dic y posteriores):* cuentas/movimientos en LittleFS con saldos en RAM (leer un saldo ~4 ms); microSD a 10 MHz (`SD_SPI_FREQUENCY_HZ`, ~640 KB/s; volver = 4000000); movimientos guardados primero en el diario `journal/pendientes.ndjson` de la SD + cola en RAM y pasados a la flash tras 30 s en reposo (`storage_manager.deferredService`): ya NO parpadea al transferir (confirmado por el usuario); copia `historial/AAAA-MM.ndjson` con revisión de integridad (`history_mirror`: la flash manda, la copia dañada se reconstruye; `HISTORY CHECK`); respaldo diario `respaldos/datos_AAAA-MM-DD.respaldo` y semanal de configuración `config_AAAA-MM-DD.respaldo` (NVS completo, con contraseñas Wi-Fi, solo en la SD) con horario automático (`backup_service`, NVS `banco_bkp`) y hora de creación; avisos en la campanita; pruebas de corte de luz, SD sacada y guardar sin SD: OK. *Compilado, COMMITEADO (`9555799`, `4b8bb72`, `9f1c596`, sin push), NO CARGADO y SIN VALIDAR:* al volver la SD se revisa copia y diario; sondeo de la SD cada 60 s en reposo / 15 s en uso (`probeSuspect`); respaldo diario sin límites (calcula el tamaño real, tope 4 MB) con todos los `tact_*.bin` y `evaluacion/`. *Siempre SIN VALIDAR:* recuperación automática de la SD tras el fallo de arranque del CH422G, SD llena, respaldo semanal por su horario real. Herramientas: `SD DIAG ...`, `SD PUSH` (`tools/storage/sd_push.py`), `STORAGE INFO|BENCH`, `BACKUP NOW|LIST|VERIFY|CONFIG|DELETE`, `HISTORY CHECK`.
**Decisiones del usuario.** La flash manda y la SD es copia; NO habrá restauración (si la flash falla se bloquea con aviso y se restaura a mano); 14 respaldos diarios y la configuración semanal en archivo nuevo, verificado, y solo entonces se borra el anterior; NO debe existir límite de alumnos ni de actividades; historial consultable solo del mes en curso; reposo de 30 s; compactar cuentas a 64 KB; los datos actuales son de PRUEBA (~35 movimientos, suma 773) y al final se hace un reseteo (avisar alumno y monto antes de cada movimiento de prueba).
**Pendiente (siguiente paso exacto).** 1) Con la placa libre y autorización: BUILD, cargar y probar `BACKUP NOW` + `BACKUP VERIFY` (deben aparecer secciones `eval_*` y `tact_*`), sacar y meter OTRA tarjeta en reposo (el aviso tarda hasta ~1 min y la copia se rehace) y el semanal a su hora. 2) SD llena. 3) Etapa 5 (compactar `accounts.ndjson`, hoy ~3 KB; no urgente). 4) Etapa 3 (recortar la flash) APLAZADA: depende de `activity_claim_storage_manager` + `getMovementById`, `teacher_data` y los lectores por offset. 5) Sin límite de actividades: `teacher_activity_store.*` (hoy 40 actividades y 40 participantes) tiene cambios SIN COMMIT de otro chat; no tocarlo y, al terminar, ajustar `list_activity_files` de `backup_manager.cpp` si cambia el nombre de los archivos. 6) Commit/push (el usuario decide) y reseteo final.
**Cuidado.** No tocar GT911/I²C0 ni el CS del CH422G sin fase específica (el sondeo de la SD comparte ese bus: si el touch pierde toques o sale «Sin microSD» sin razón, sospechar de él); no formatear; quien escriba `accounts.ndjson` debe llamar `invalidateAccountCache()`; los movimientos se leen SOLO con `storage_manager.readMovements/getMovementCount` (incluyen la cola pendiente); los respaldos guardan hashes de claves y tarjetas, nunca imprimirlos; no copiar `datos_sd/` a la SD; el aviso nuevo de la campanita se agrega al FINAL del enum de `notice_log`.

## ÁREA 4 · Wi-Fi y hora

**Estado (2026-12-30; mi código está en commit `5174904`, sin cambios sueltos en `wifi_manager.*`):** hasta 8 perfiles en NVS (`banco_wifi`), rotación automática, olvidar una o todas y corregir clave. Clasifica fallos (`WRONG_PASSWORD`, `NO_SIGNAL`, `OTHER`) por el motivo de desconexión; una clave guardada rechazada no se reintenta sola. Entradas inválidas de NVS se omiten y la lista se compacta (`profiles_locked_` bloquea guardar/olvidar si falla). Cada desconexión imprime `[WiFi] Desconexion: motivo=N rssi=M`. NTP sincroniza al conectar. La pantalla de Wi-Fi es del ÁREA 1.
*Compilado y cargado (COM4; ahora dentro del ELF que cargó Diseño):* todo lo anterior. *Validado por el usuario:* clave errónea muestra el mensaje; red apagada reconecta sola; arranque normal con perfiles válidos. *SIN VALIDAR:* texto «Sin señal»; red guardada rechazada que pide la clave al tocarla (solo ocurre si el router cambia la clave); NVS corrupta; el diagnóstico `Desconexion` nunca se leyó en un log.
**Pendiente (siguiente paso exacto):** el usuario abre el Monitor de PlatformIO (COM4, 460800), espera «Sistema listo» y escribe `SD DIAG STEP WIFI` (~4 min); pegar las líneas `Desconexion`, `Sin conexion`, `Conectado` y `[SD-STEP]` para decidir la causa de las caídas (200 = beacons perdidos, 8 = pedida por el firmware). Menores: lista llena (8) solo avisa; `isSynchronized()` baja un momento al reconectar; sin aviso fuera del menú Wi-Fi si se rechaza la clave.
**Cuidado:** sin hora los movimientos se rechazan (`STORAGE_TIME_UNSYNCED`); nunca imprimir ni documentar contraseñas; `wifi_credentials.h` está versionado y debe quedar vacío.

## ÁREA 5 · NFC (PN532)

**Estado (2026-12-18, validado por el usuario):** PN532 por UART2/HSU (`Serial0`, GPIO43/44, 115200). Funcionan acceso con tarjeta (alumno y maestro), «Verificando tarjeta», Transferir «Con tarjeta», rechazo de tarjeta no registrada y aviso de lector desconectado. Vínculos en NVS `banco_cards`: hash salado (HMAC-SHA256) del UID, máximo 64, una tarjeta por alumno; la del maestro en `banco_acc` (`t_card`). El respaldo diario ya incluye la tabla (ÁREA 3).
**Pendiente:** «Desvincular» sin eliminar al alumno: POR DECIDIR; sin probar: tarjeta ya usada por otro alumno, tarjeta del maestro intentando vincularse a un alumno y tabla llena; falta API exportar/importar en `card_registry` si se restaura; elección del diseño físico de tarjetas (ÁREA 11).
**Cuidado:** no pasar el PN532 a I²C ni reutilizar GPIO43/44; logs por USB nativo; la tarjeta solo identifica; el UID del maestro está en `uid_maestro.local` (ignorado por git, repositorio público); no inventar ni imprimir UIDs.

## ÁREA 6 · Panel Maestro, API y sincronización (incluye los datos de alumnos, ÁREA 10 cerrada)

**Estado (2026-12-31, bloque cerrado).** *Validado en placa:* sincronización Wi-Fi **terminal → Panel**. *SIN VALIDAR:* **Panel → terminal**, parpadeo/memoria al guardar. *En commit, sin push; pruebas en PC bien (41 de evaluación/comparación y `tsc`), sin ver en navegador:* «Restaurar copia», pie de «Comparar», borrados (quedan en «No cambiar»), dos pestañas, dictado T1 (regla de la terminal) y foto dañada.
**Para probar con la placa:** (0) revisar la pila de `loop()` (punto 1); (1) «Descargar copia»; (2) `npm run dev` en `panel-maestro/`, terminal: Configuración › Sincronizar; (3) cambiar UNA nota, «Traer datos», «Vale el Panel», «Sincronizar»; mirar parpadeo/reinicio; (4) volver a bajar y comparar con la copia; regresar la nota.
**Lista por prioridad:** 1) firmware: medir/ampliar la pila de `loop()` al guardar (probable reinicio, sin medir); 2) probar Panel → terminal con UNA nota (no agregar columnas), comparar con `Documents\BancoEscolar-sd-20261231\` y regresarla; 3) asignaturas por Wi-Fi (firmware); 4) importar alumnos solo en terminal y rotular pantallas demo; 5) id fijo de rubro (con Diseño) y luego actividades solo lectura; 6) saldos y movimientos solo lectura: exige permiso, hoy NO se comparte dinero. Después: matemáticas en terminal, escribir desde el Panel, límite de envío (192 KB) para grupos grandes.
**Notas:** al borrar, la terminal conserva la columna vacía. Calificaciones por asignaturas: por decidir.
**Cuidado:** HTTP sin cifrar; no copiar `datos_sd/` ni «Para la terminal» a la microSD; sin datos personales en documentos.

## ÁREA 7 · OTA

**Estado:** compilado con `BANCO_OTA_ENABLED=0`; solo preparación (`ota_manager`, `docs/OTA_3A_PREPARACION_SEGURIDAD.md`), sin validar. **Pendiente:** todo; no avanzar sin fase autorizada (exige el Panel conectado).

## ÁREA 8 · Documentación, herramientas y entorno

**Estado:** documentación alineada con el código el 2026-12-09; hoy está atrasada en la parte de UI (`references/ui.md`, `references/roadmap.md` línea 92 y `docs/DISENO_UI.md` aún hablan del modo seguro). **Pendiente:** reflejar los cambios de arquitectura en `references/`; commit cuando el usuario lo pida.

## ÁREA 9 · Diagnóstico y captura de pantalla por USB/serie (DIAG.1)

**Estado (2026-12-30, cierre del bloque):** todo lo mío está en commit (`79a537f`, `cffe9ba`, `06b5a4f`; sin push) y no hay archivos míos sin commit.
**Compilado y cargado en la placa (COM4, medido):** captura por USB nativo con compresión RLE (768,000 a ~100 KB, 25 bloques, transferencia ~0.4 s). Ráfaga PC: `python tools/diag1/diag1_rafaga.py --cuadros N` (~1.4 s por cuadro; hojas de 6 en `capturas_terminal/historial/`). Disparo en la terminal: mantener la franja de fecha y hora (dice «Enviando foto...»).
**Uso:** abrir `capturas_terminal/ESCUCHAR_CAPTURAS.bat`. Desde el chat: `diag1_escuchar.py --detener`, luego `diag1_receiver.py --port COM4 --mode request --baud 460800 --timeout 60 --output capturas_terminal` y reabrir el `.bat`.
**SIN VALIDAR:** pulsación larga con el firmware con RLE (solo se probó el modo `request` desde la PC); cable desconectado a mitad; «Foto» sin escucha; abandono a los 5 s; la lentitud de ~62 s medida antes (hoy ~4 s) no se explicó.
**Siguiente paso (necesita aprobación del usuario):** ofrecido y sin respuesta: gesto de ráfaga en la terminal (toca `main.cpp`, `photo_event`/`show_photo_area`, compartido con ÁREA 1; la escucha armaría hojas). Alternativa: enviar solo las zonas que cambian. Limpiar textos de «modo seguro»: ÁREA 1 (`ui_theme.cpp`, `evaluation_demo.h`, `configuration_preview_screen.cpp`, `lv_conf.h`) y ÁREA 8 (docs).
**Cuidado:** `terminal_capture.cpp` también despacha `SD DIAG`, `BACKUP` y `STORAGE` (ÁREA 3) y rechaza si DIAG.1 no está en `IDLE`; con NFC activo (GPIO43/44) logs y captura van por USB nativo; no tocar GT911/I²C0 ni RGB/PSRAM; los COM cambian (`pio device list`).

## ÁREA 10 · CERRADA (pasada al ÁREA 6, 2026-12-27). Historial en `bitacora.md` (solo buscar palabras, no leerlo).

## ÁREA 11 · Arte (iconos e imágenes para Diseño)

**Responsable:** Codex. Recursos en `arte/lote_NN/`; Diseño integra con `tools/art/png_a_lvgl.py` y `add_badge_mark`.
**Estado (2026-12-31):** Lotes 1 a 8 y marca eduKdata entregados e integrados por Diseño; validación de lo integrado pendiente según sus notas. Lote 9 terminado en `arte/lote_09/`: cinco PNG RGBA de 96×96 (Asistencia, Presente, Retardo, Falta y Pago de actividad), originales, manifiesto, prompts, catálogo y lámina claro/marino `#0F1F42`. Dimensiones/transparencia PASS (5/5); revisión visual realizada. Generados con image_gen integrado, paleta del logo eduKdata y estilo del Lote 7. Sin firmware, BUILD ni carga.
**Decisiones:** mantener los nombres `icono_asistencia`, `icono_presente`, `icono_retardo`, `icono_falta`, `icono_pago_actividad`; todos en `png/prioridad_1/`. Las imágenes representan estados, no definen reglas de asistencia ni pagos.
**Pendiente:** usuario/Diseño revisan `arte/lote_09/catalogo.html` o `vista_conjunto.png`; Diseño agrega el lote al convertidor, integra y valida en placa. Sin más pedidos gráficos abiertos encontrados. Tarjetas NFC de alumno/maestro: elección del usuario y medición física antes del arte final.
**Cuidado:** no confundir recurso generado con integración o validación en placa. Originales fuera de git; cuidar memoria. Procesos propios de exportación/comprobación terminados y PIDs comprobados ausentes; sin conexiones temporales creadas.


## Procedimientos útiles (Windows)

- **Capturas:** tras cada ronda, pasar las capturas a hojas de 6 en `capturas_terminal/historial/`, revisarlas y borrar las sueltas; solo las hojas se conservan.
- `pio` no está en el PATH: `& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" ...`. BUILD: `pio run -e esp32-s3-devkitc-1`. **No lanzar dos compilaciones a la vez** (se bloquea `.pio`).
- Dos USB-C: **UART** (CH343) y **USB nativo** (VID 303A:1001, COM4 la última vez); los COM cambian (`pio device list`). Abrir el puerto reinicia la placa (~14 s). Diagnóstico por serie a 460800, terminador LF: `SD DIAG INFO | LIST | TEST | STEP`, `BACKUP NOW | LIST | VERIFY`, `STORAGE INFO`.
- Pruebas de contrato (no prueban hardware): `tools/storage/check_sd_external_cs.py`, `tools/storage/test_sd_*.py`, `tools/web/test_panel_http_contract.py`, `test/test_*_contract.py`.

## Bitácora
Está en `bitacora.md` (no leerlo; solo buscar palabras). Máximo 2 líneas por bloque.
