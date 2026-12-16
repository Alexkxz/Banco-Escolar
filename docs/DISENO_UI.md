# Especificación de diseño de la interfaz (decidida con el usuario)

Estado: **diseño acordado, SIN IMPLEMENTAR y SIN VALIDAR en la placa.** Se redacta por pantallas mientras no hay terminal; se aplica al código cuando la placa esté disponible. Lo que contradiga al código aún no implementado es objetivo, no estado actual.

## 1. Pantalla de inicio (decidido)

- **Se conserva tal cual:** barra superior y logo. Al usuario le gusta como está.
- Es la pantalla estática a la que se regresa tras un tiempo de espera agotado o al cancelar. Desde ella se elige el método de inicio de sesión.

## 2. Inicio de sesión

Dos métodos, elegidos desde la pantalla de inicio.

### 2.1 Con tarjeta NFC
1. El usuario elige la opción de tarjeta. Se abre una pantalla de espera con **ventana de 5 segundos** para acercar la tarjeta.
2. Si no se acerca en 5 s, **regresa a la pantalla de inicio**.
3. Si se lee una tarjeta: el UID se resuelve a una identidad (`student_id` o maestro).
   - Corresponde a un **maestro** → entra a la interfaz del maestro.
   - Corresponde a un **alumno** → entra a la interfaz del alumno.
4. La tarjeta solo identifica; nunca guarda saldo ni historial.

### 2.2 Sin tarjeta (selector de usuario + contraseña)
- **Selector con avatares:** lista de usuarios con su imagen; se toca uno y abajo se captura la **contraseña numérica de 8 dígitos** con teclado numérico en pantalla.
- **El maestro aparece en el mismo selector**, con su propio espacio. No hay entrada aparte.
- **Avatares:** todos los alumnos están hoy en un solo grupo, así que se muestran todos. La imagen del avatar se **extrae del almacenamiento** (microSD); por eso el almacenamiento debe quedar bien resuelto. Decidido: archivo pequeño por usuario (~96×96 px) y, si falta la imagen, iniciales sobre un color. **Formato exacto y tamaño final por definir y optimizar al implementarlo** (SIN VALIDAR: memoria interna justa y carga desde la SD sin probar; objetivo: que cargue rápido).

### 2.3 Cuenta regresiva de la tarjeta (decidido)
- Un **anillo que se va vaciando** durante los 5 s. Más adelante se podrá sustituir por una animación; por ahora, el anillo.

### 2.4 Tarjeta no registrada o error de lectura (decidido)
- Aviso breve y regreso a la pantalla de inicio.

### 2.5 Contraseña incorrecta (decidido)
- Tras **3 intentos fallidos**, el usuario se **bloquea 30 segundos**.
- Se **envía una notificación al maestro** indicando quién intentó entrar.
- **Campanita** en la interfaz del maestro con contador; al tocarla se abre la lista de notificaciones, lo más reciente primero, para seleccionar y ver. Permanecen hasta que el maestro las marca como vistas.
- El **bloqueo se conserva tras reiniciar la placa** (si no, reiniciar sería una forma de saltarlo).
- Pendiente: si queda en historial (requiere hora válida, ver memoria.md).

## 3. Preguntas abiertas

- Formato y tamaño final del avatar (ver 2.2).
- Cuántas notificaciones se guardan como máximo.

## 4. Dependencias (no existen todavía)

- Tabla persistente UID ↔ `student_id` y roles (memoria.md, Área 5).
- Base de datos de usuarios y contraseñas; guardarlas con hash, nunca en claro (aún sin diseñar).
- Hasta entonces, el flujo solo puede maquetarse con datos demo.

## 5. Pantallas siguientes

Interfaz del alumno y del maestro: se definirán más adelante, con ajuste fino de detalles cuando haya más desarrollo.

---

## 6. Distribución detallada (propuesta, pantalla 800×480) · SIN VALIDAR en la placa

**Base de estilo (se conserva el tema azul actual de la placa):** fondo `0xF3F8FD`, tarjetas blancas con borde azul `0x1267D6`, cabecera azul marino con logo (60×60) a la izquierda y tarjeta de fecha/hora (212×72) a la derecha, acentos `0x1E88FF` y cian `0x27D7FF`, dorado `0xFFD75A` para monedas y destacados, verde `0x398C68` éxito, rojo `0xC8555D` error. Fuentes: `banco_escolar_font_16` (texto) y `_26` (títulos). Márgenes laterales de 18 px, esquinas de 24 px en tarjetas grandes. Alturas: cabecera `HEADER_HEIGHT` (verificar valor exacto al implementar).

**Limpieza previa acordada:** el usuario eligió quedarse con el diseño azul que está en la placa (las funciones `create_arcade_*` que `create_student_home` y otras llaman). Las versiones antiguas son **código muerto** (quedan tras un `return` temprano) y se eliminarán en un bloque propio de limpieza, con BUILD antes y después.

### 6.1 Inicio (elige cómo entrar)
```
┌──────────────────────────────────────────────┐ y=0
│ [logo]  Banco Escolar          [fecha / hora]│ cabecera
├──────────────────────────────────────────────┤ y≈100
│        ¡Bienvenido!  (26 px)                 │ y≈112
│        ¿Cómo quieres entrar? (16 px)         │
│ ┌────────────────────┐ ┌────────────────────┐│ y=170..380
│ │   [icono NFC 96]   │ │ [icono usuario 96] ││ 2 tarjetas
│ │    Con tarjeta     │ │ Con usuario y clave││ 368×210 c/u
│ │ Acerca tu tarjeta  │ │ Elige tu nombre    ││ hueco 28 px
│ └────────────────────┘ └────────────────────┘│
│ [Sistema listo][NFC][Wi-Fi]            [⚙]   │ barra estado y≈406..462
└──────────────────────────────────────────────┘
```
- Tarjetas: x=18 y x=414, borde azul 2 px; al tocar, relleno `0xEAF4FC` (feedback existente).
- El título de cabecera pasa de "Acceso con tarjeta" a "Banco Escolar".
- Pregunta abierta: el engranaje (Configuración) hoy está en esta barra. Con login, ¿se mueve al menú del maestro? (propuesta: sí; en el inicio solo estado.)

### 6.2 Espera de tarjeta (5 s)
```
┌ cabecera: "Con tarjeta"                [Volver]┐
│ ┌────────────────────────────────────────────┐ │ tarjeta 764×266, y=118
│ │   ( anillo 212 )      Acerca tu tarjeta    │ │
│ │  ( [tarjeta]  )       (26 px)              │ │
│ │  (    5      )        Tienes 5 segundos    │ │
│ │   ( anillo )          [   Cancelar   ]     │ │
│ └────────────────────────────────────────────┘ │
└ barra de estado ───────────────────────────────┘
```
- Mismo esquema actual: columna izquierda 318 px con el anillo, derecha 410 px con texto.
- **Anillo:** `lv_arc` de 212 px, grosor ~12, cian→azul eléctrico, se vacía de 360° a 0° en 5 s (timer ~50 ms). Dentro: icono de tarjeta reducido (~130×84) y el número de segundos restantes (26 px).
- Al agotarse: regreso a 6.1. **Cancelar/Volver:** igual.
- **Tarjeta leída:** el anillo se completa en verde, "Hola, <nombre>" y entra a su interfaz.
- **Tarjeta no registrada:** la tarjeta cambia a `icono_advertencia`, "Tarjeta no registrada", "Volviendo al inicio…" ~2,5 s y regresa a 6.1.

### 6.3 Selector de usuario (sin tarjeta)
```
┌ cabecera: "¿Quién eres?"               [Volver]┐
│ ┌─────┐ ┌─────┐ ┌─────┐ ┌─────┐                │ y=112
│ │ (o) │ │ (o) │ │ (o) │ │ (o) │  avatar 96     │ casillas 179×150
│ │Maest│ │Ana  │ │Luis │ │ ... │  nombre 16 px  │ hueco 16
│ └─────┘ └─────┘ └─────┘ └─────┘                │
│ ┌─────┐ ┌─────┐ ┌─────┐ ┌─────┐                │ y=274
│ └─────┘ └─────┘ └─────┘ └─────┘                │
│              ◄   ● ○   ►                       │ paginador y≈436
└────────────────────────────────────────────────┘
```
- 4 columnas × 2 filas = **8 por página**, con paginador. El maestro ocupa la primera casilla, con borde dorado y etiqueta "Maestro".
- Avatar circular 96×96 con borde azul; el seleccionado, borde dorado y fondo `0xEAF4FC`. Si falta la imagen: iniciales sobre color.
- Memoria: el chat de almacenamiento ya midió el formato real: **JPEG 128×128 (~5 KB) en la SD**, decodificado a PSRAM en ~130 ms c/u (RGB565 ≈ 32 KB c/u). Se cargan solo los 8 visibles y se liberan al cambiar de página. Tamaño en pantalla: 96 px (escalado) o 128 px; decidir al verlo en la placa.
- Pregunta abierta: ¿cuántos alumnos hay en total? Define si basta una página o se necesita paginador.

### 6.4 Contraseña (8 dígitos)
```
┌ cabecera: "Escribe tu clave"           [Volver]┐
│ ┌────────────┐  ● ● ● ○ ○ ○ ○ ○   (8 puntos) │ y≈120
│ │  avatar 96 │                                │
│ │  Ana (26)  │  ┌──────┐┌──────┐┌──────┐      │ teclado
│ │ ¿No eres   │  │  1   ││  2   ││  3   │      │ y=170..432
│ │  tú?       │  │  4   ││  5   ││  6   │      │ teclas 144×58
│ └────────────┘  │  7   ││  8   ││  9   │      │ hueco 10
│  x=18..290      │Borrar││  0   ││Limpiar│     │
│                 └──────┘└──────┘└──────┘ x=310..762
└────────────────────────────────────────────────┘
```
- Columna izquierda: avatar, nombre y un enlace "¿No eres tú?" que vuelve a 6.3. Columna derecha: 8 puntos (círculos de 28 px, hueco 14 px) y teclado numérico de 3×4.
- Los dígitos **no se muestran**, solo puntos que se llenan. **Entra automáticamente** al completar el 8.º dígito (sin botón Entrar).
- **Clave incorrecta:** los puntos se tiñen de rojo y se vacían; texto "Clave incorrecta. Te quedan N intentos".
- **3.er fallo:** el teclado se desactiva, aparece `icono_candado` y "Espera 30 s" con cuenta regresiva; se notifica al maestro (campanita). El bloqueo sobrevive al reinicio.
- La clave del maestro también es de 8 dígitos (pregunta abierta: ¿se desea más larga o alfanumérica solo para él?).

### 6.5 Elementos nuevos que esto exige
Ver `docs/ELEMENTOS_VISUALES.md`: iconos de tarjeta, usuario, candado, advertencia y avatar genérico. El anillo y los puntos de clave se dibujan por código.

### 6.6 Usuarios dinámicos (decidido con el usuario)
- Hoy hay **13 alumnos** (+ el maestro = 14 usuarios → 2 páginas de 8). La lista **no es fija**: el panel del maestro permitirá **agregar, eliminar y modificar** alumnos, y el selector del inicio se actualiza con eso.
- Propuestas (SIN VALIDAR): tope de ~30 usuarios; cargar solo los avatares de la página visible y liberarlos al cambiar de página; eliminar un alumno pide confirmación y **no borra su historial de Áureos**; el alta incluye clave de 8 dígitos y, si aplica, vincular tarjeta NFC.
- Pantalla de gestión de alumnos del maestro: por diseñar.

### 6.7 Decisiones cerradas (sustituyen a lo contrario de arriba)
- **Selector:** botones de página (◄ ►) para recorrer los avatares; alumnos en **orden alfabético**. El maestro va en la primera casilla, fija (propuesta; confirmar).
- **Al elegir un avatar,** se despliega la captura de contraseña con el teclado **solo numérico** (sin letras por ahora). Detalle de espacio: 800×480 no alcanza para ver la cuadrícula y el teclado a la vez, así que el despliegue se hace como transición en la misma pantalla: la cuadrícula cede su lugar al avatar elegido (izquierda) y al teclado (derecha), con enlace "¿No eres tú?" para volver (ver 6.4).
- **Clave: exactamente 8 dígitos, numérica, longitud fija** (se descarta el rango de 8 a 12).
- **El engranaje de Configuración sale del inicio** y pasa al menú del maestro. Solo el maestro puede verla y modificarla; los alumnos no. La barra de estado del inicio queda solo con los indicadores (Sistema, NFC, Wi-Fi).

---

## 7. Inicio del alumno (decidido por el usuario; medidas propuestas, SIN VALIDAR)

**Decisiones del usuario**
- **Salir sale de la barra superior.** Pasa a la **esquina inferior izquierda**, botón **rojo**, algo más grande que ahora (sin exagerar) para que se vea y se toque fácil.
- **Cierre por inactividad: 15 s** sin actividad dentro de su usuario → cierra la sesión y regresa al inicio (6.1), para que nadie modifique la cuenta de otro.
- **Menú de una sola página, 4 botones:** Mi cuenta · Mi progreso · Mis metas · Logros. **El alumno no registra entradas ni salidas** (2026-12-16): eso lo hace el maestro (§15).

**Distribución propuesta (800×480)**
```
┌──────────────────────────────────────────────┐
│ [logo]  Inicio                  [fecha / hora]│ barra superior sin Salir
├──────────────────────────────────────────────┤ y≈100 (verificar HEADER_HEIGHT)
│ [avatar] Nombre · grado          ( A ) SALDO │ tarjeta saldo 752×76, y=108
│                                    130 Áureos │
│ ┌──────────────────┐ ┌──────────────────┐    │ y=196..288
│ │ [ico] Mi cuenta  │ │ [ico] Reg. entrada│   │ botones 368×92
│ │  Consulta...     │ │  Agregar Áureos   │   │ x=24 y x=408
│ └──────────────────┘ └──────────────────┘    │
│ ┌──────────────────┐ ┌──────────────────┐    │ y=300..392
│ │ [ico] Mi progreso│ │ [ico] Reg. salida │   │
│ └──────────────────┘ └──────────────────┘    │
│ [ ⏻ Salir ]               [◄]  ● ○  [►]      │ y=408..462
└──────────────────────────────────────────────┘
```
- **Botones de menú:** 368×92 (hoy 368×72), icono ilustrado de 64×64 a la izquierda, título en fuente de 26 px y descripción corta en 16 px. Fondo blanco, borde de color por sección (azul, naranja, verde…), esquinas de 20 px.
- **Salir:** 160×54, rojo `0xC8555D`, texto blanco, esquina inferior izquierda (x=24, y=408). Visible en ambas páginas.
- **Paginador:** abajo a la derecha: flecha ◄, puntos de página (● actual) y flecha ►, botones de 64×54. En la 1.ª página ◄ va atenuada; en la última, ►.
- Página 2: dos botones en la fila superior; el resto vacío (o un aviso "Pronto habrá más").
- **Tarjeta de saldo:** se conserva a la vista, más baja (76 px) para dar espacio a los botones. Se quita la palabra "DEMO" cuando los datos sean reales.

**Inactividad (15 s)**
- Cualquier toque reinicia el contador. Aplica a todas las pantallas del alumno, no solo al inicio.
- Propuesta: avisar en los últimos 5 s ("Cerrando sesión en 5…") para que no se pierda una captura por sorpresa.
- Si hay una operación a medias (por ejemplo, teclado de Áureos o confirmación), se **cancela sin registrar movimiento**.
- Pregunta abierta: ¿el maestro tiene el mismo tiempo o uno más largo (propuesta: más largo)?
- **Aviso de cierre ("Cerrando sesión en 5…") confirmado por el usuario, también para el maestro.** Tiempo de inactividad del maestro: pendiente (propuesta: igual que el alumno, 15 s).
- Se deja el panel del alumno para revisarlo después; se continúa con el panel del maestro (sección 8).

---

## 8. Notificaciones del maestro (ventana emergente; propuesta, SIN IMPLEMENTAR)

**Decidido por el usuario**
- Al tocar la campanita se abre una **ventana emergente** sobre la pantalla actual; el fondo se atenúa para enfocar la ventana.
- Ahí se ve todo lo que la terminal ha ido notificando.
- Al **cerrar**, desaparece el número del contador de la campanita y se regresa a la pantalla en la que estaba, sin cambiar de pantalla.

**Propuesta de diseño (800×480)**
```
┌ fondo atenuado (negro ~60 %) ─────────────────┐
│     ┌───────────────────────────────────┐     │
│     │ 🔔 Notificaciones (2 nuevas)  [ X ]│     │ ventana 640×340
│     ├───────────────────────────────────┤     │ centrada, borde dorado
│     │ ● Ana · 3 intentos fallidos        │     │ filas 600×64
│     │   Bloqueada 30 s       hace 2 min  │     │ nuevas: punto y fondo
│     │ ● Luis · Tarjeta no registrada     │     │ resaltado
│     │   Sin vincular          hace 9 min │     │
│     │ ○ Wi-Fi reconectado     hace 1 h   │     │ leídas: sin punto
│     ├───────────────────────────────────┤     │
│     │            [ Cerrar ]              │     │
│     └───────────────────────────────────┘     │
└───────────────────────────────────────────────┘
```
- **Fondo:** LVGL no tiene desenfoque barato y la memoria interna está muy justa. Se usa una **capa negra semitransparente (~60 %)**, que da el mismo efecto de foco. Un blur real queda descartado salvo que se pruebe y quepa en memoria (SIN VALIDAR).
- **Cada aviso:** punto de "nuevo", quién o qué, descripción corta y cuándo (la hora exige NTP válido; sin hora se muestra "sin hora").
- **Lista:** lo más reciente arriba, con desplazamiento vertical. Máximo propuesto de 20 guardados; los más viejos se descartan.
- **Cerrar:** botón X, botón "Cerrar" o tocar fuera de la ventana. Al cerrar, todo lo mostrado pasa a "leído" y el contador de la campanita se quita. Los avisos siguen en la lista (como leídos) hasta que se descarten por el tope.
- **Disponible desde cualquier pantalla del maestro** (propuesta): la campanita vive en la barra superior común, no solo en el menú.
- **Tipos previstos:** intentos fallidos y bloqueo de un alumno; tarjeta no registrada; errores de la microSD o del Wi-Fi; actividad o cobro pendiente. Los demás se añaden después.

### 6.8 Dónde se guardan los usuarios (decidido con el usuario)
- **Lista de usuarios en LittleFS** (memoria interna): nombre para mostrar, grado, número de lista, archivo de avatar, vínculo con tarjeta NFC y la clave **solo como hash con sal** (nunca en claro ni en el repositorio). Aviso: con 8 dígitos el hash es fácil de adivinar si alguien vuelca la memoria; el bloqueo de 30 s protege la pantalla, no la memoria.
- **Avatares y respaldo de la lista en la microSD.** Si falta el avatar, iniciales sobre color.
- **Los nombres reales no se escriben en el código ni en los documentos:** se cargan desde la pantalla de Alumnos (alta). La demo actual (`provisional_data.cpp`) es provisional y se sustituirá.
- **Orden de implementación:** 1) pantalla de Alumnos (alta, edición, baja); 2) guardado en LittleFS; 3) el selector de inicio de sesión lee esa lista en vez de la lista fija.
- El nombre que se muestra en el selector es un campo editable por alumno (puede diferir del nombre completo del registro).

---

## 9. Alumnos del maestro (gestión; propuesta aprobada, SIN IMPLEMENTAR · SIN VALIDAR)

### 9.1 Lista
```
┌ Alumnos  (N registrados)              [ + Alta ]┐ título y botón y≈52
│ ┌──────────────────────────────────────────────┐│ y=112
│ │ (o) Nombre para mostrar   3.º A   NFC ✓  Clave ✓││ fila 752×60
│ │ (o) ...                           NFC —  Clave ✓││ 4 filas por página
│ └──────────────────────────────────────────────┘│ hueco 8
│ [ Volver ]                       [◄]  ● ○  [►]  │ y=388
└──────────────────────────────────────────────────┘
```
- Orden alfabético; avatar pequeño (44 px, iniciales si falta); indicadores de tarjeta NFC y clave: ✓ configurada, — pendiente.
- Tocar una fila abre la edición del alumno. Volver (botón secundario, no rojo) regresa al menú.

### 9.2 Alta y edición (misma pantalla)
Campos:
- Nombre completo (texto), Nombre para mostrar (texto, es el del selector).
- Grado (selector numérico), Grupo (letra), Número de lista (selector numérico).
- Clave de 8 dígitos (numérica; en edición, "Cambiar clave"; nunca se muestra la actual).
- Avatar: "Elegir imagen" desde la microSD (opcional, se puede poner después).
- Tarjeta NFC: "Vincular tarjeta" (usa la pantalla de vinculación NFC).
Botones: Cancelar, Guardar. En edición, además **Eliminar alumno** (rojo).
Validación: nombre para mostrar obligatorio, único; clave de exactamente 8 dígitos; número de lista no repetido.

### 9.3 Teclado en pantalla (reutilizable)
- Al tocar un campo de texto, el teclado ocupa la parte inferior (~y 170–440) y el campo queda visible arriba.
- Letras completas, **ñ**, acentos (á é í ó ú ü), mayúsculas/minúsculas, fila de números y tecla de símbolos. Hay que construirlo propio: el de LVGL no trae acentos ni ñ. Medir memoria en la placa (SIN VALIDAR).

### 9.4 Eliminar
- Ventana emergente atenuada (igual que las notificaciones): "¿Eliminar a <nombre>? Su historial de Áureos se conserva." [Cancelar] [Eliminar].
- Pregunta abierta: ¿pedir además la clave del maestro para confirmar? (propuesta: sí, por ser una acción difícil de revertir.)

### 9.5 Datos y límites
- Se guarda en LittleFS (ver 6.8). Tope propuesto ~30 usuarios. Escritura atómica con copia de respaldo en la microSD.
- Cambios de alumnos no deben alterar saldo ni movimientos (el `student_id` es la identidad y no se reutiliza).

---

## 10. Decisiones de diseño (usuario y Claude)
- **Temas:** **claro y oscuro, con opción para cambiar** (decidido por el usuario). Se elige en Configuración, que solo ve el maestro. El firmware real ya tiene `AppTheme::LIGHT/DARK`; la maqueta usa hoy colores fijos oscuros en `ui_theme.h` y deberá pasar a paleta en tiempo de ejecución al llevarla al firmware. Pendiente: tema por defecto (propuesta: claro, el que le gusta al usuario).
- **Eliminar alumno:** exige la clave del maestro además de la confirmación (decidido por el usuario).
- **Inactividad del maestro:** igual que el alumno, **15 s con aviso "Cerrando sesión en 5…"** (el usuario descartó los 2 minutos).
- **Escuela:** "Ignacio Allende" (dato del usuario). Se muestra en el Inicio junto a la pregunta de bienvenida.
- **Avatares:** iniciales sobre color por ahora; fotos desde la microSD después.
- Criterio de trabajo: lo de diseño lo decide Claude y lo informa; se pregunta solo lo que toca datos, seguridad o acciones difíciles de revertir.

---

## 11. Estado de la maqueta y reglas comunes (2026-12-10)

**Estado común de las secciones 12 a 18:** implementada en la maqueta (`src/ui/...`, vista previa en `tools/display/preview_main.cpp`); compilada; subida a la placa el 2026-12-10; **SIN VALIDAR físicamente**, salvo lo que el usuario ya aprobó: **Inicio del alumno, espera de tarjeta con anillo de colores, y Mi cuenta con Historial en una sola pantalla**. Cada pantalla recibe una estructura `Info` y un `Actions` (callback) del coordinador; en la maqueta todos los datos son **de EJEMPLO** (nombres genéricos tipo "Alumno A", sin datos reales, sin UIDs reales, sin claves reales). Las medidas de abajo salen del código y **prevalecen sobre las propuestas** de las secciones 6 a 9 cuando difieren (por ejemplo botones del menú 368×96 en vez de 368×92).

**Inactividad global (decisión del usuario; cambió de 30 s a 15 s el 2026-12-10)**
- Todas las pantallas con sesión (alumno, maestro y sistema) usan el mismo guardián (`student_idle_guard`): **15 s sin tocar la pantalla** cierran la sesión y regresan al inicio (acción `TIMEOUT` hacia el coordinador).
- **Aviso en los últimos 5 s:** a los 10 s sin actividad aparece, junto al botón "Regresar" (zona y≈404), el texto dorado "Cerrando sesión en N..." con cuenta regresiva; cualquier toque reinicia el contador y oculta el aviso.
- Si hay una ventana abierta (confirmación, teclado) el aviso se pasa al frente y, al expirar, la operación se cancela **sin registrar movimiento**.
- Excepciones: la espera de tarjeta (§12) tiene su propia ventana de 5 s; la pantalla de actualización (§18.3) no activa el guardián mientras se está actualizando.

**Ventanas atenuadas (patrón común):** capa negra al ~60 % que cubre 800×480 y absorbe los toques (no cierra al tocar fuera), con una ventana centrada de borde de color según la acción. Se usa en confirmaciones, teclados, resultado, detalle de logro, cobro, vinculación de tarjeta, olvidar red y actualizar.

**Controles comunes:** "Regresar" 160×44 en (24, 400), azul; paginador a la derecha con flechas 64×44 (o 64×52) y texto "N / M" (flecha atenuada en el primer/último extremo); botones sólidos con relleno opaco también al presionar.

---

## 12. Espera de tarjeta con anillo (implementada en la maqueta; aprobada por el usuario)

**Propósito:** ventana de 5 s para acercar la tarjeta NFC (sustituye a lo propuesto en 6.2).

**Distribución (800×480):** cabecera "Con tarjeta"; tarjeta 752×262 en (24, 124), borde azul 2 px, esquinas 24. Izquierda: anillo `lv_arc` de **212 px** (grosor **22**, extremos redondeados) en (69, 25) dentro de la tarjeta; dentro, icono de tarjeta dibujado (100×64, borde dorado, texto NFC) y número de segundos (fuente 48). Derecha (desde x=352): título "Acerca tu tarjeta" (26 px), "Tienes N segundos", botón **Cancelar** 260×56 en (410, 118) y, solo en la maqueta, dos botones de demostración 184×48 ("Demo: no registrada", "Demo: tarjeta leída").

**Comportamiento**
- **Anillo de 5 s** que se vacía de 360° a 0° (temporizador de 50 ms) y **cambia de color de forma continua: azul → verde → amarillo → naranja → rojo**; el número de segundos toma el mismo color.
- Se agota el tiempo o se pulsa Cancelar: regresa al inicio.
- **Tarjeta leída:** el anillo se llena en verde con una marca de aprobado y "¡Tarjeta leída!"; a los 2,5 s continúa a la interfaz (en la maqueta, al inicio del alumno de ejemplo).
- **Tarjeta no registrada:** anillo rojo con "!", "Tarjeta no registrada", "Volviendo al inicio..."; a los 2,5 s regresa al inicio.
- **Datos:** ninguno; el UID real solo lo aporta el lector (UART2) cuando se conecte. Los botones demo no existirán en el firmware real.

---

## 13. Inicio del alumno y navegación (aprobado por el usuario)

**Propósito:** menú principal del alumno con su saldo a la vista.

**Distribución:** tarjeta de saldo 752×100 en (24, 52), borde dorado: avatar circular 80 px (iniciales en la maqueta; en el firmware, foto de la microSD), nombre (26 px) y grado, moneda dorada "A" y "Mi saldo: N Áureos" a la derecha. **Tocar la tarjeta abre Mi cuenta.** Menú de **una página con 4 botones**: botones **368×104**, esquinas 20, columnas x=24 y x=408, filas cada 116 px desde y=164; cada botón lleva una insignia de 68×68 con letras provisionales (CTA, PRG, MET, LOG), título (26 px) y descripción corta. **Salir:** 176×52 rojo en (24, 392).

**Contenido:** Mi cuenta (Saldo e historial) · Mi progreso (Cómo voy) · Mis metas · Logros.

**Acciones:** cada botón navega a su pantalla; Salir y la inactividad (15 s con aviso, ver §11) cierran la sesión y regresan al inicio. **Datos (Info):** nombre, grado y saldo en texto (EJEMPLO).

---

## 14. Mi cuenta e Historial en una sola pantalla (aprobado por el usuario)

**Propósito:** ver el saldo y los movimientos sin cambiar de pantalla (sustituye la idea de dos pantallas separadas).

**Distribución:** tarjeta de saldo 752×84 en (24, 52) (moneda, "Mi saldo", cantidad, y a la derecha nombre y grado); **filtros** en forma de botones 176×40 en y=146 ("Todos", "Entradas", "Salidas"; el activo en azul); lista en (24, 196) con **4 filas por página** de 752×46 (paso 50): signo +/- en círculo, motivo, fecha/hora y monto; fondo verde pálido en entradas y rojo pálido en salidas. Abajo: Regresar y paginador 240×44 en (536, 400) con "N / M".

**Comportamiento:** el filtro reinicia a la página 1; sin resultados muestra "Aún no hay movimientos". **Se quitó a propósito el filtro "Pendientes"** (decisión de diseño: al alumno no le sirve ver pendientes de sincronización). **Datos (Info):** nombre, grado, saldo y lista de movimientos (monto con signo, motivo, fecha); todo de EJEMPLO.

---

## 15. Registrar entrada / Registrar salida (solo el maestro)

**Propósito:** que el maestro agregue o retire Áureos a un alumno. Se abre desde **Finanzas**: tocar un alumno → ventana con su nombre y saldo → "Registrar entrada" o "Registrar salida". Al terminar o regresar vuelve a Finanzas. Una pantalla compartida: el modo entrada usa verde y el de salida naranja.

**Distribución:** encabezado 752×60 en (24, 52) con el título, el nombre del alumno y "Saldo: N Áureos"; cantidad elegida en grande (fuente 48 + "Áureos") en un cuadro 752×76 en y=122; **montos rápidos 5 / 10 / 20 / 50** (176×64, y=210, suman a lo ya elegido); "Otra cantidad" (azul) y "Poner en 0" (gris), 368×56 en y=286; línea de aviso dorada en y=354; Regresar (24, 400) y **Continuar** 220×52 en (556, 396).

**Reglas**
- **Tope por entrada: 10000 Áureos.** **La salida está limitada al saldo** del alumno.
- Los montos rápidos que excedan el límite se atenúan; avisos: "Llegaste al máximo", "Es todo su saldo", "No tiene Áureos para retirar" (salida con saldo 0).
- **Otra cantidad:** ventana atenuada 640×336 con teclado numérico (1 a 9, Borrar, 0, Limpiar; sin cero inicial, hasta 5 dígitos), visor grande y mensaje "Máximo N" / "Solo tienes N"; Aceptar solo si es mayor que 0 y no excede el límite.
- **Confirmación:** ventana 600×352 "¿Agregar N Áureos?" / "¿Retirar N Áureos?" con "Saldo actual", "Saldo nuevo" y **motivo obligatorio** (entrada: Depósito, Extra, Corrección; salida: Compra, Conducta, Corrección; decididos por el usuario el 2026-12-16); Confirmar / Cancelar.
- **Resultado de 3 s:** "¡Listo!", "Saldo nuevo: N Áureos", "Volviendo a Finanzas...". Mientras dura el resultado no se puede cancelar.
- Inactividad: cancela sin registrar movimiento (§11).

**Datos (Info):** modo (entrada o salida), nombre, saldo actual y tope de entrada. En el firmware real el movimiento lo registra el coordinador al recibir `CONFIRMED`; en la maqueta no se guarda nada.

---

## 16. Progreso del alumno: Mi progreso, Fluidez lectora y Dictado

- **Mi progreso:** dos tarjetas grandes 368×292 (y=94), x=24 y x=408, esquinas 24. Fluidez lectora (azul) y Dictado (naranja): insignia de 72 px dibujada por código (barras ascendentes / lápiz), valor grande (fuente 48) con unidad, frase corta y botón "Ver detalle". Tocar la tarjeta abre el detalle. **Info:** valor, unidad y frase de cada tarjeta (EJEMPLO).
- **Gráfica de barras mensual (común a los dos detalles):** título y selector de mes (flechas 56×44 y nombre del mes) en y≈52; **tres tarjetas resumen** 240×76 (y=106); panel de la gráfica 752×196 en (24, 192) con leyenda arriba y hasta **MAX_BARS** barras (alto máximo 100 px, mínimo 6, valor encima y fecha debajo). Sin datos: "Aún no hay..." centrado.
- **Fluidez lectora:** resumen ÚLTIMA (PPM), MEJOR (PPM) y NIVEL; barras de palabras por minuto coloreadas por nivel: **Apoyo (rojo), Cerca del estándar (ámbar), Estándar (verde), Avanzado (azul)**.
- **Dictado de oraciones:** resumen ÚLTIMO (errores), PALABRAS y MEJOR (menos errores); barras naranjas de errores por dictado; si un dictado no se aplicó, la barra es gris y dice "N/A"; nota dorada "Menos errores es mejor".
- **Navegación:** las flechas de mes piden el mes anterior/siguiente al coordinador (la maqueta los cambia con datos de ejemplo); Regresar vuelve a Mi progreso; inactividad global (§11).

---

## 17. Mis metas y Logros (alumno)

- **Mis metas:** lista de **2 tarjetas por página**, 752×144 (paso 152) desde y=90: título, nivel, valor actual y meta a la derecha, **barra de progreso 600×22** con porcentaje, y debajo un consejo. Color por avance: azul, dorado desde 75 %, verde al 100 % (tarjeta con fondo verde pálido y "Meta lograda"). Paginador abajo; vacío: "Aún no tienes metas". **Info:** título, nivel, textos de valor/meta, porcentaje y consejo (EJEMPLO).
- **Logros:** contador "N de M logros" arriba a la derecha; **4 medallas por página** de 170×190 (paso 194) en y=110: círculo de 64 px (dorado con marca de aprobado si está ganada; gris con candado dibujado si no), nombre y estado "Ganado" / "Pendiente". **Tocar una medalla abre una ventana atenuada 480×290** con nombre, descripción, "Logro ganado" / "Aún por ganar" y Cerrar. Indicación "Toca una medalla para ver los detalles". **Info:** nombre, descripción y si está ganada (EJEMPLO).

---

## 18. Pantallas del maestro y del sistema (maqueta)

Todas heredan §11 (inactividad de 15 s con aviso, ventanas atenuadas, Regresar 160×44). Navegación en la maqueta: el menú del maestro abre Actividades, Alumnos (Cuentas), Finanzas, Tarjetas NFC, Actualizaciones, Almacenamiento, Configuración y Desarrollo; Configuración abre Wi-Fi y Almacenamiento y vuelve al menú del maestro.

### 18.1 Alumnos y formulario de alta/edición
- **Lista:** título y contador "N alumnos · N de 30" (dorado si está lleno); **Agregar alumno** 220×52 verde (deshabilitado al llegar al tope); **4 filas por página** 752×60 (paso 68) desde y=116, **orden alfabético**: avatar de 44 px (iniciales), nombre, grado/grupo en dorado, "Lista N" y marca "Vinculada" / "Sin vincular" (tarjeta NFC). Tocar una fila abre la edición. Vacío: "Aún no hay alumnos...". **Info:** filas (nombre para mostrar, grado y grupo, número de lista, si tiene tarjeta) y tope (EJEMPLO).
- **Formulario (alta y edición, misma pantalla):** avatar de vista previa de 96 px con iniciales; filas desde y=100 (paso 54), campos desde x=384: **Nombre para mostrar** (abre teclado), **Grado** (1.º a 6.º) y **Grupo** (A a F) con botones - y +, **Número de lista** (1 hasta el máximo), **Archivo de avatar** (solo texto de ejemplo, no editable aún) y **Clave de 8 dígitos** (se abre un teclado numérico; los dígitos se descartan, solo se marca "Clave nueva"). **Guardar** (220×52) solo se habilita con nombre y clave; en edición aparece **Eliminar alumno** (rojo) que pide la **clave del maestro de 8 dígitos** (decisión de §10; en la maqueta no se verifica) antes de borrar.
- **Teclado de nombre:** ventana atenuada 760×338 con visor, letras QWERTY con **ñ y vocales acentuadas (á é í ó ú ü)**, Mayús (con mayúscula automática al inicio de cada palabra), Borrar, Limpiar, Espacio, Cancelar y Aceptar; máximo 28 bytes. Altura de 338 px: ver "Pendiente de pulir".

### 18.2 Actividades (lista, asistente y cobro)
- **Lista:** título y pestañas **Activas / Finalizadas / Canceladas** (148×40); **3 tarjetas por página** 752×82 (paso 86) desde y=98 con franja de color, nombre, "tiempo · N alumnos", etiqueta de estado y flecha; paginador al centro; **Nueva actividad** 240×52 verde. Tocar una tarjeta abre el cobro de esa actividad.
- **Asistente "Nueva actividad" (3 pasos en una pantalla):** indicador de pasos arriba. **1 Datos y tiempo:** nombre (el botón "Cambiar" aún no hace nada, sin teclado), "Sin tiempo" / "Con tiempo" y minutos de 5 a 120 en pasos de 5. **2 Alumnos:** cuadrícula de **8 por página** (4×2, celdas 176×112) con casilla de selección, "Todos" / "Ninguno", contador "Seleccionados: N de M" y paginador; hace falta al menos uno. **3 Monto y resumen:** teclado numérico (hasta 4 dígitos), "Monto por alumno" y resumen (actividad, alumnos, tiempo, por alumno, **total**). Botones Regresar/Atrás y Siguiente (Guardar en el paso 3). Al guardar, ventana "Actividad guardada: Activa. No inicia cobros ni modifica saldos." con "Ver actividades".
- **Cobro de la actividad:** tarjeta 752×76 con nombre, detalle, monto por alumno (sin insignia; se quitó "ACCESO DEV" a petición del usuario); **4 filas por página** 752×48 (paso 54) con avatar, nombre, "Saldo: N Áureos", estado Pendiente/Cobrado y botón **Cobrar** (naranja). Cobrar abre una confirmación atenuada 600×310 ("Saldo antes" / "Saldo después"); si el saldo no alcanza muestra "Saldo insuficiente" y deshabilita Confirmar. Resumen "Cobrados N de M". **Info:** actividades, alumnos con saldo y estado (EJEMPLO); la maqueta descuenta solo en pantalla.

### 18.3 Finanzas, Tarjetas NFC y sistema
- **Finanzas:** tres tarjetas 240×84 (y=92): **Áureos en circulación**, **Movimientos de hoy** y **Pendientes de sincronizar** (dorada si hay pendientes, verde si no); orden **Nombre / Saldo** (azul el activo) y paginador; **4 filas por página** 752×38 (paso 40, desde y=224) con iniciales, nombre, saldo y último movimiento. Botones **Ver movimientos** y **Exportar** (solo avisan al coordinador). Datos de EJEMPLO.
- **Tarjetas NFC:** chip del estado del lector (conectado / desconectado / sin comprobar); **4 filas por página** 752×66 (paso 72) desde y=96 con nombre, "UID: parcial" (en la maqueta un valor genérico, nunca un UID real) o "Sin tarjeta", chip Vinculada/Sin vincular y botones **Vincular** o **Cambiar** + **Quitar**. Vincular abre una ventana 600×310 "Acerca la tarjeta" con **anillo de 5 s azul→rojo**, "Vincular a: <alumno>", Cancelar y dos botones de demostración ("leída" → "Tarjeta vinculada", 1,5 s; "ya usada" → "Esa tarjeta ya pertenece a otro alumno", 2,5 s y reintenta).
- **Configuración:** 4 tarjetas 368×110 (Wi-Fi, Hora y fecha, **Tema** con interruptor, Almacenamiento) con insignia de letras y estado en texto. El interruptor de tema solo alterna el texto Claro/Oscuro en la maqueta.
- **Wi-Fi (3 pasos: Redes, Clave, Resultado):** lista de **4 redes por página** 752×52 (paso 58) con barras de señal, candado si es segura o "Abierta", etiqueta "Conectada" y botón **Olvidar** (confirmación atenuada 480×220); la red conectada no se vuelve a elegir. **Clave:** campo con asteriscos y "Mostrar/Ocultar", teclado QWERTY propio con Mayús, 123/ABC, Espacio y Borrar, **mínimo 8 caracteres** (máx. 32) para habilitar Conectar; el texto se borra al salir del paso. **Resultado:** "Conectando..." (demo de 2,2 s), "Conectado" o "No se pudo conectar" con Reintentar/Listo; botón de demostración Éxito/Fallo. Redes de EJEMPLO, sin claves reales.
- **Actualizaciones (OTA):** tarjeta 752×188 con la versión actual, estado ("Al día", "Hay una actualización", "Sin conexión"), última revisión o versión nueva y barra de progreso mientras actualiza; **Buscar actualización** y **Actualizar ahora** (368×64). Actualizar pide la **clave del maestro de 8 dígitos** (ventana 680×330 con aviso "No apagues la terminal durante la actualización"; si es incorrecta, "Clave incorrecta"). Versiones de EJEMPLO.
- **Almacenamiento:** dos tarjetas 368×196, **Memoria interna** y **Tarjeta microSD**, con estado (Lista / No detectada), barra de uso (verde, dorada desde 70 %, roja desde 90 %), "N % usado", "Usado X de Y" y "Libre"; línea "Alumnos guardados / Movimientos"; botones **Revisar** y **Actualizar**. Cifras de EJEMPLO.
- **Desarrollo:** tarjeta "Capturar pantalla por USB" con estado (No conectada / Lista / Capturando), última captura y botón **Capturar ahora** (solo con estado Lista), y tarjeta "Información de la compilación" (versión y fecha). Solo para desarrollo.

---

## 19. Pendiente de pulir

- **Reglas de los logros: sin definir.** Qué hace ganar cada medalla y sus textos son de ejemplo.
- **Metas de dictado por porcentajes: sin definir** (cómo se mide el avance de una meta de dictado).
- **Iconos provisionales (letras)** en los botones del menú, insignias y tarjetas de configuración hasta tener los iconos de `docs/ELEMENTOS_VISUALES.md`.
- **Avatares reales de la microSD:** la maqueta usa iniciales sobre color; falta cargar el JPEG y definir el almacenamiento (ver 2.2 y 6.3).
- **Tema claro/oscuro:** la maqueta es **oscura**; el firmware real debe tener **ambos** (ver §10) y pasar los colores a paleta en tiempo de ejecución.
- **Teclado de nombre alto (338 px):** revisar en la placa si deja espacio suficiente para el visor y si las teclas se tocan bien.
- **Todos los datos son de EJEMPLO:** alumnos, saldos, movimientos, actividades, redes, versiones y cifras de almacenamiento; nada proviene de datos reales ni de la base de usuarios (§4).
- Pendiente de validar en la placa todo lo de las secciones 11 a 18 que el usuario aún no aprobó (se aprobaron Inicio del alumno, espera de tarjeta y Mi cuenta con Historial).

## 20. Requisitos de datos reales (2026-12-14, solo maqueta)

Estas reglas sustituyen a lo que digan las secciones anteriores sobre los mismos puntos.

- **Nombres:** hasta unas 40 letras; dos líneas (16 px si no caben en la fuente mayor).
- **Grupo:** opcional; sin grupo se muestra solo el grado.
- **Fluidez:** tres niveles (Requiere apoyo, Cerca del estándar, Estándar). Metas y nivel llegan como parámetros.
- **Sin dato:** una medición vacía se muestra como "Sin dato", nunca como cero.
- **Dictado:** errores por fecha y una calificación.
- **Comprensión lectora (pantalla nueva):** por lectura, literal, inferencial y crítica de 0 a 3, con decimales (barra y número); 4 lecturas por página. Se abre desde Mi progreso, que ahora tiene tres tarjetas.
- **Flechas de página:** azules si se pueden usar, gris claro si no.
