# Intercambio de datos académicos entre terminal y Panel Maestro

**Estado (2026-12-18): el usuario ELIGIÓ el registro de cambios (eventos) en lugar de seguir solo con el resumen por alumno. Formato aprobado en lo esencial; falta confirmar el denominador 3 de comprensión. Nada está implementado.** Ojo: desde el 2026-12-16 la terminal ya escribe el resumen por alumno con `src/services/roster_store.*` (lo hizo el chat de integración); el registro se agrega por debajo y el resumen se sigue generando para las pantallas. Hecho original: PROPUESTA del 2026-12-15. Complementa PM.10A y el ÁREA 6 de `memoria.md`; no los reemplaza. Sin datos de alumnos en este documento: los valores son inventados.

## 1. Punto de partida

- **Terminal:** hoy solo *lee* de la microSD un resumen por alumno (`banco_escolar/`, generado desde el Excel). No escribe datos académicos.
- **Panel:** ya define el registro académico en `panel-maestro/src/services/schoolDomain.ts` (`AcademicRecord`): `READING {ppm}`, `DICTATION {total_words, correct_words}`, `COMPREHENSION {scores por aspecto, denominators}`, con `student_id`, `school_date` (AAAA-MM-DD), `version` y `recorded_at`. Asistencia es otro tipo aparte.
- **Reglas ya decididas (PM.10A):** la terminal es la fuente primaria; se guarda primero en local; cada operación lleva `operation_id` y un reintento idéntico no se duplica; el mismo `operation_id` con otro contenido se rechaza; el servidor no sobrescribe saldos.

**Propuesta central:** usar **un solo registro académico para ambos lados**, igual al del Panel. El resumen por alumno de la terminal pasa a ser una copia calculada, no el dato real.

## 2. El registro (evento)

Un renglón por dato, que solo se agrega:

```json
{"v":1,"op":"T1-000123","dev":"T1","sid":5,"kind":"READING","date":"2026-09-01",
 "d":{"ppm":63},"at":1788300000,"origin":"TERMINAL","ver":1}
```

| Campo | Significado |
|---|---|
| `op` | `operation_id`; único y estable. Es la base de la idempotencia. |
| `dev` | Dispositivo que lo creó (terminal o Panel). |
| `sid` | `student_id` (el número de lista). |
| `kind` | `READING`, `DICTATION` o `COMPREHENSION` (y más adelante `ATTENDANCE`). |
| `date` | Fecha escolar, AAAA-MM-DD. |
| `d` | Contenido: `{ppm}`, `{total_words, correct_words}` o `{scores:{L,I,C}, denominators:{L,I,C}}`. |
| `at`, `origin` | Cuándo y desde dónde (`TERMINAL` o `PANEL`). |
| `item` | Número de lectura (solo comprensión). Junto con `sid`, `kind` y `date` forma la clave lógica. |
| `ver`, `base` | `ver`: versión; una corrección es la misma clave con `ver`+1, nunca se edita en sitio. `base`: la `ver` que el autor veía al corregir (para detectar conflictos, ver 6.1). |

**Sin dato:** no se escribe renglón. Una medición vacía («-»), un dictado no hecho o una lectura «0, 0, 0» (no realizada) **no generan registro**. Así nunca se confunde con un cero real y no cuentan en promedios.

## 3. Archivos en la microSD (terminal)

```
academico/
├── eventos-AAAA-MM.ndjson   un registro por línea; solo se agrega; es lo real
├── pendientes.ndjson        operaciones sin confirmar por el Panel (cola durable)
└── resumen/NN.json          resumen por alumno; se regenera; lo usan las pantallas
```

Estimación: unos 550 registros por ciclo para 13 alumnos, menos de 100 KB. La terminal lee el resumen (rápido) y nunca depende de recorrer todos los eventos.

## 4. Las dos direcciones

- **Terminal → Panel:** los eventos nuevos quedan en `pendientes`; al haber conexión se envían por lote; el Panel responde con un ACK por `operation_id`; solo entonces se marcan como sincronizados.
- **Panel → Terminal:** el Panel crea el registro (carga inicial, alta o corrección) como comando autorizado; la terminal lo valida, lo guarda como evento y lo confirma. Las correcciones llegan como nueva versión.
- **Carga inicial desde el Excel:** única vez; el convertidor genera estos mismos eventos (en lugar del resumen) y se importan en el Panel o en la PC. Después el Excel no se vuelve a usar.

## 5. Diferencias detectadas que hay que resolver

1. **Dictado:** el Excel guarda *errores*; el Panel guarda *palabras correctas*. Conversión: `correct_words = total_words − errores`.
2. **Niveles de velocidad lectora: RESUELTO (2026-12-15, con la tabla de la escuela que mostró el usuario).** Cuatro niveles: requiere apoyo, se acerca al estándar, estándar y avanzado. Para 3.º: menor que 60 / 60 a 84 / 85 a 99 / mayor que 99; para 4.º: menor que 85 / 85 a 99 / 100 a 114 / mayor que 114. Los cortes del Panel (primer valor de cada nivel: 3.º [60, 85, 100], 4.º [85, 100, 115]) son correctos. Los números de la tabla del Excel son el primer valor de «se acerca» y el último de «se acerca» y de «estándar»; el convertidor ya los traduce.
3. **Comprensión:** el Panel exige `denominators`. Supuesto del Excel: 3 puntos por aspecto; por confirmar.
4. **Calificación de dictado: RESUELTO (decisión del usuario).** Un dictado no hecho cuenta como 0 errores, como en el Excel. Se calcula sobre el calendario de dictados (punto 6.2).

## 6. Decisiones del usuario (2026-12-15)

- **Fuente de verdad:** el Excel ya no se usa. Los datos reales son los de la terminal (JSON hoy, eventos después). Su conversión es una carga inicial única.
- **Quién corrige:** principalmente el Panel; la terminal también tendrá una opción de maestro «modificar datos» (se elige fluidez, dictado o lectura y se guarda en el archivo de la terminal). Esa pantalla se diseña primero (ÁREAS 1 y 2). **Por eso ambos lados pueden editar, y el formato debe resolver conflictos (punto 6.1).**
- **Dictado no hecho:** cuenta como 0 errores en la calificación, como el Excel. No genera registro, pero el resumen lo cuenta (punto 6.2).
- **0, 0, 0 en comprensión:** lectura no realizada; no genera registro.

### 6.1 Correcciones desde los dos lados

- **Clave lógica** de un dato: `sid` + `kind` + `date` + `item` (`item` = número de lectura de comprensión; vacío en velocidad y dictado). Hay un solo valor vigente por clave.
- **Corrección** = nuevo renglón con la misma clave y `ver`+1, más `base` = la `ver` que el autor tenía a la vista. Nunca se edita ni se borra un renglón anterior (queda el historial de quién cambió qué).
- **Sin conflicto:** si `base` es igual a la `ver` vigente del receptor, la corrección se aplica.
- **Conflicto:** si `base` es menor que la `ver` vigente y el contenido difiere (los dos lados corrigieron lo mismo sin verse), el receptor **no sobrescribe**: guarda ambos y marca la clave «en conflicto». El maestro elige uno desde el Panel, y esa elección es un renglón nuevo con `ver` mayor. Mientras tanto la terminal muestra el último valor confirmado.
- **Borrar un dato** = renglón de la misma clave con `d` vacío (`{"del":true}`), no eliminación física.
- Quién escribe: solo sesión de maestro en terminal; en el Panel, solo el maestro autenticado (se registra en `dev` y `origin`).

### 6.2 Calificación de dictado con dictados no hechos

El resumen calcula la calificación sobre las **fechas de dictado del trimestre**, no sobre los renglones existentes: una fecha sin renglón cuenta con 0 errores. Hace falta por eso un **calendario de dictados** (fecha y total de palabras de cada uno), que se guarda aparte y también viaja en la sincronización.

## 7. Fases propuestas (sin código hasta aprobar este documento)

1. Acordar este formato (decisiones del punto 6 ya tomadas; falta tu visto bueno al formato, a las reglas de conflicto y al denominador 3 de comprensión).
2. Panel: importador del Excel a eventos y lectura de este formato (en demo, con datos ficticios).
3. Terminal: escribir y leer `academico/` en la microSD; el módulo `roster` cambia por dentro y las pantallas no se rehacen.
4. Sincronización real (PM.13): conflictos, orden de eventos, reintentos y recuperación tras cortes.

## 8. Asignaturas y rubros (implementado, 2026-12-29)

A diferencia de lo anterior, esto ya funciona: la terminal lo escribe (`src/services/evaluation_store.cpp`) y el Panel lo lee y lo escribe (`panel-maestro/src/evaluation/catalog.ts`). Carpeta `banco_escolar/evaluacion/`; los valores del ejemplo son inventados.

```
indice.json    {"v":1,"sig":3,"asig":[1,2]}
asig_1.json    {"v":2,"id":1,"nombre":"Materia","color":0,"icono":"libro","campos":["Campo"],
                "trim":[[{"n":"Rubro","p":60,"c":1,"k":"dictado"}],[],[]]}
```

- `id`: estable y nunca reutilizado; `sig` es el siguiente. `asig` define qué asignaturas existen y su orden.
- `color` / `c`: 0 a 7 (rojo, azul, verde, amarillo, morado, turquesa, rosa, gris).
- `icono`: se omite sin icono. `libro`, `lapiz`, `calculadora`, `matraz`, `globo`, `reloj_arena`, `balanza`, `balon`, `paleta`, `nota_musical`, `dialogo`, `engranaje`, `corazon`, `bombilla`, `estrella`, `hoja`.
- `k`: se omite sin vínculo. `fluidez`, `dictado`, `comprension`, `operaciones`, `tablas`; uno por asignatura y trimestre.
- `trim`: siempre tres listas. Un archivo `v:1` trae `rubros` y se lee como primer trimestre.
- Límites: 40 asignaturas, 12 rubros por trimestre (suman 100 como máximo, enteros), 8 campos por asignatura; nombres de 31 bytes UTF-8 (campos, 39).
- Los campos formativos viajan por nombre. La lista completa vive en la memoria interna de la terminal (`banco_fld`): un campo sin asignatura no llega al Panel, y renombrarlo en el Panel crea uno nuevo en la terminal.
- Si un `asig_<id>.json` no se puede leer, su id se conserva en `asig` y `sig` no baja (terminal y Panel).
- El intercambio es manual (archivos por la microSD) y reemplaza la lista completa: no hay fusión ni detección de conflictos. Antes de editar en el Panel, cargar lo que tenga la terminal.

## 9. Sincronización por Wi-Fi (programada el 2026-12-30, SIN probar en la placa)

Terminal: `src/network/panel_sync.cpp`; Panel: `panel-maestro/src/evaluation/wifi.ts`. Solo responde mientras el maestro tiene abierta Configuración > Sincronizar; cada entrada genera un código de 6 dígitos y 5 códigos erróneos la bloquean. HTTP sin cifrar: usar solo en la red de la escuela.

| Ruta (`?code=`) | Qué hace |
|---|---|
| `GET /api/sync/data` | `{"v":1,"rev","files":{"manifiesto.json","alumnos.json","alumnos/NN.json"},"photos":[ids]}` |
| `GET /api/sync/photo&id=N` | JPEG de la foto |
| `POST /api/sync/apply&rev=R` | `{"files":{...}}` en texto plano. Solo manifiesto y alumnos existentes. 409 si los datos cambiaron desde `rev`. Todo o nada (copia, diario y relectura, como `roster_store`) |
| `POST /api/sync/photo&id=N` | Cuerpo en base64. Solo si el alumno no tiene foto |

No se comparten dinero, tarjetas, nombres ni asignaturas.

