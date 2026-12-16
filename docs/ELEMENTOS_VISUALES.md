# Elementos visuales requeridos (lista viva, lista para usar como prompt)

Este archivo se va ampliando conforme se diseña cada pantalla. El usuario lo pasa a un generador de imágenes (ChatGPT/Codex) para producir los recursos. Los tamaños son **propuestas** hasta validarlos en la placa (pantalla 800×480; memoria interna muy justa, así que cada imagen debe ser pequeña).

## Estilo común (incluir siempre en el prompt)

Iconos e ilustraciones para una terminal educativa de **primaria**: banca moderna con detalles coloridos y amigables. **Desde 2026-12-14 el tema claro es el predeterminado y el oscuro es opcional: cada recurso debe verse bien sobre ambos fondos** (claro: blanco y azules muy pálidos; oscuro: azul marino). Por eso llevan un contorno propio un poco más oscuro y no dependen del fondo. Paleta de la identidad: **azul marino** (fondo), **azul eléctrico** (acentos), **dorado** (monedas y destacados), con toques de color vivo. Estilo plano con ligero relieve y borde suave, esquinas redondeadas, sin texto dentro de la imagen, **fondo transparente (PNG)**, legible a tamaño pequeño sobre fondo claro y oscuro. Un solo estilo coherente en todo el conjunto.

## Condiciones técnicas (para quien genere o convierta)

- PNG con transparencia, **cuadrados**, entregados al tamaño exacto indicado (sin reducir después con pérdida).
- Mínimo de colores y sin degradados finos si es posible: se convertirán a un formato ligero para LVGL.
- Nombre de archivo en minúsculas, sin espacios, como se indica en cada elemento.

## Lista

| # | Archivo | Qué es | Dónde se usa | Tamaño propuesto | Estado |
|---|---|---|---|---|---|
| 1 | `icono_campana.png` | Campanita de notificaciones, dorada con contorno suave. Variante con punto rojo pequeño para "hay avisos" (`icono_campana_aviso.png`). | Cabecera del maestro; abre la lista de notificaciones | 48×48 | Por generar |
| 2 | `icono_tarjeta_nfc.png` | Tarjeta con ondas de señal, acercándose a un lector. | Opción "Con tarjeta" del inicio de sesión | 96×96 | Por generar |
| 3 | `icono_usuario_contrasena.png` | Silueta de persona con un candado o teclado numérico. | Opción "Con usuario y contraseña" | 96×96 | Por generar |
| 4 | `icono_candado.png` | Candado cerrado, tono cálido. | Usuario bloqueado 30 s | 64×64 | Por generar |
| 5 | `icono_advertencia.png` | Triángulo o círculo de aviso amigable, no alarmante. | Tarjeta no registrada, error de lectura | 64×64 | Por generar |
| 6 | `avatar_generico.png` | Avatar neutral amigable, de respaldo. | Cuando un usuario no tiene imagen | 96×96 | Por generar |
| 7 | `moneda_aureo.png` | Moneda dorada con una "B" (la del logo). | Saldos de Áureos, historial, transferencias | 32×32 y 48×48 | Por generar |

## Se dibuja por código (no requiere imagen)

- **Anillo de cuenta regresiva** de 5 s (arco de LVGL que se vacía).
- Barras de progreso, tarjetas con borde y degradados simples.

## Ya existente

- Logo (moneda dorada "B", azul marino, azul eléctrico) y su fuente con acentos en `src/fonts/`.

## Pendiente de definir al diseñar cada pantalla

Iconos del menú del alumno (Mi cuenta, Historial, Progreso, Logros, Transferir), iconos de métodos de pago/cobro y de las secciones del maestro. Se añadirán aquí cuando se decidan.

## Avatares de usuarios (aparte)

Las imágenes reales de cada alumno y del maestro se guardarán en la microSD. Su formato y tamaño final se decide al implementarlas (ver `memoria.md`, Área 1).

## Menú del alumno (añadido al definir el Inicio del alumno)

Mismo estilo común de arriba. Se muestran a 64×64 sobre un fondo de color por sección; entregar a ese tamaño exacto.

| # | Archivo | Qué es | Tamaño | Estado |
|---|---|---|---|---|
| 8 | `icono_mi_cuenta.png` | Cartera o alcancía con una moneda dorada. | 64×64 | Por generar |
| 9 | `icono_registrar_entrada.png` | Moneda entrando a una alcancía (flecha hacia adentro). | 64×64 | Por generar |
| 10 | `icono_mi_progreso.png` | Gráfica de barras ascendente con una estrella. | 64×64 | Por generar |
| 11 | `icono_registrar_salida.png` | Moneda saliendo de una alcancía (flecha hacia afuera). | 64×64 | Por generar |
| 12 | `icono_mis_metas.png` | Diana o bandera de meta. | 64×64 | Por generar |
| 13 | `icono_logros.png` | Trofeo o medalla dorada. | 64×64 | Por generar |
| 14 | `icono_salir.png` | Puerta con flecha de salida, en blanco (va sobre botón rojo). | 40×40 | Por generar |

Las flechas de página (◄ ►) y los puntos del paginador se dibujan por código.

## Lote 1 para Arte (ÁREA 11): solo lo esencial, lo que NO se puede hacer por código (2026-12-15)

Orden de prioridad. Entregar PNG con transparencia al tamaño exacto; Diseño los convierte a un formato ligero para LVGL (en la memoria de programa, sin gastar RAM). Todo lo demás se dibuja por código y **no se pide**.

| Prioridad | Archivos | Qué es | Tamaño | Para qué |
|---|---|---|---|---|
| 1 | `moneda_aureo_32.png`, `_48.png`, `_96.png` | Moneda dorada con la "B" del logo | 32, 48, 96 | Hoy es un círculo dorado con una letra; sale en saldos, historial y transferencias. La de 96 se anima. |
| 1 | `alcancia_128.png` | Alcancía amigable con la ranura arriba, vista de frente | 128×128 | **Animación de transferencia:** Registrar entrada (la moneda cae a la alcancía) y Registrar salida (la moneda sale). Diseño mueve la moneda por código; no hacen falta fotogramas. |
| 1 | `icono_mi_cuenta`, `icono_registrar_entrada`, `icono_mi_progreso`, `icono_registrar_salida`, `icono_mis_metas`, `icono_logros` (`.png`) | Los seis del menú del alumno (descripciones en la tabla de arriba, #8 a #13) | 64×64 | Hoy son letras provisionales (CTA, ENT, PRG, SAL...). |
| 1 | `icono_actividades`, `icono_alumnos`, `icono_finanzas`, `icono_tarjetas_nfc` (`.png`) | Menú del maestro: lista con palomita; personas; monedas con gráfica; tarjeta con ondas | 64×64 | Hoy son letras (ACT, ALU, A$, NFC). |
| 2 | `medalla_01.png` a `medalla_08.png` | Ocho medallas distintas: primer ahorro, lector constante, cero errores, buen compañero, puntual, gran meta, ahorrador estrella, súper lector | 72×72 | Pantalla de Logros. La versión "bloqueada" (gris) la genera Diseño por código. |
| 2 | `avatar_generico_128.png` | Avatar neutral amigable | 128×128 | Respaldo cuando un alumno no tiene foto. Las fotos reales salen de la microSD. |
| 2 | `icono_tarjeta_nfc.png`, `icono_usuario_clave.png` | Tarjeta con ondas; persona con candado | 96×96 | Dos tarjetas de la pantalla de bienvenida. |
| 3 | `icono_wifi`, `icono_hora`, `icono_tema`, `icono_almacenamiento` (`.png`) | Los cuatro de Configuración | 48×48 | Hoy son letras (WIF, HOR, TEM, ALM). |

**No se piden (van por código):** flecha de regresar, casa de "pantalla principal" y demás símbolos de LVGL (`LV_SYMBOL_LEFT`, `LV_SYMBOL_HOME`...), anillo de cuenta regresiva, barras, puntos de paginador, palomita de éxito, avatares con iniciales, marcos de avatar, colores de fondo, versiones grises y movimientos (caída de moneda, brillo, rebote).

**Si más adelante se quiere una animación de varios fotogramas** (por ejemplo, la alcancía que se llena): pedirla aparte, con 4 a 6 fotogramas de 128×128; cada fotograma cuesta unos 32 KB en memoria de programa, por eso no es parte del lote 1.

## Lote 2 para Arte (ÁREA 11): lo que faltó del Lote 1 (2026-12-15)

El Lote 1 quedó aprobado e integrado en la maqueta. Faltan iconos en el menú del maestro (página 2), que hoy siguen con letras (CFG, OTA, DEV), y los símbolos de aviso. Mismo estilo, formato y reglas que el Lote 1 (PNG transparente al tamaño exacto, legible en tema claro y oscuro).

| Prioridad | Archivo | Qué es | Tamaño | Para qué |
|---|---|---|---|---|
| 1 | `icono_configuracion.png` | Engrane amigable | 64×64 | Menú del maestro, «Configuración» |
| 1 | `icono_actualizaciones.png` | Flecha hacia abajo sobre una nube o un chip | 64×64 | Menú del maestro, «Actualizaciones» |
| 1 | `icono_desarrollo.png` | Pantalla con una cámara o `</>` sin texto | 64×64 | Menú del maestro, «Desarrollo» (captura por USB) |
| 2 | `icono_campana.png` | Campana (sin punto rojo; el contador se dibuja por código) | 48×48 | Notificaciones del maestro |
| 2 | `icono_candado.png` | Candado cerrado | 64×64 | Bloqueos y claves |
| 2 | `icono_advertencia.png` | Triángulo de advertencia amable | 64×64 | Avisos y errores |
| 2 | `icono_salir.png` | Puerta con flecha de salida | 40×40 | Botón «Salir» |

No se piden: flechas, palomitas, símbolos de LVGL ni versiones grises (van por código).


## Lote 3 para Arte (ÁREA 11): avatares por género y maestro (2026-12-15)

Hoy todos los alumnos usan `avatar_generico_128` (un niño). Falta la alumna y un icono para el Maestro (hoy es una "M" en un círculo). Mismo estilo, tamaño y reglas del Lote 1 (PNG transparente exacto, legible en tema claro y oscuro; el marco de color lo pone Diseño por código).

| Prioridad | Archivo | Qué es | Tamaño | Para qué |
|---|---|---|---|---|
| 1 | `avatar_alumna_128.png` | Niña de primaria, misma cara y estilo que el niño actual (uniforme, mismo trazo) | 128×128 | Alumnas en «¿Quién eres?» y listas |
| 1 | `avatar_alumno_128.png` | El niño actual, igual que `avatar_generico_128` (para tener el par con nombre claro) | 128×128 | Alumnos |
| 1 | `avatar_maestro_128.png` | Docente adulto o adulta, neutral y amable (puede llevar lentes o libro/pizarrón) | 128×128 | Tarjeta «Maestro» en «¿Quién eres?» y menú del maestro |

Nota para ÁREA 10 (datos): para elegir el avatar hace falta un campo opcional por alumno en la tarjeta (por ejemplo `genero`: `"F"`, `"M"` o vacío). Sin ese dato se usa el avatar actual. No se inventa el género a partir del nombre.

## Lote 4 para Arte (ÁREA 11): iconos de «Modificar datos» y «Mi progreso» (2026-12-15)

Hoy el botón «Modificar datos» del Menú Maestro (página 2) muestra las letras «MOD», y las tres tarjetas de datos usan símbolos provisionales de LVGL (rayo, lápiz, lista). Mismo estilo, formato y reglas de los lotes anteriores (PNG transparente al tamaño exacto, legible en tema claro y oscuro).

| Prioridad | Archivo | Qué es | Tamaño | Para qué |
|---|---|---|---|---|
| 1 | `icono_modificar_datos.png` | Libreta o tabla con un lápiz | 64×64 | Menú del maestro, «Modificar datos» |
| 1 | `icono_fluidez.png` | Cronómetro o velocímetro con un libro abierto | 72×72 | Tarjeta «Fluidez» (Modificar datos y Mi progreso) |
| 1 | `icono_dictado.png` | Lápiz escribiendo sobre una línea | 72×72 | Tarjeta «Dictado» |
| 1 | `icono_comprension.png` | Libro abierto con una lupa o una bombilla | 72×72 | Tarjeta «Comprensión» |

No se piden: flechas, palomitas, símbolos de LVGL ni versiones grises (van por código).
