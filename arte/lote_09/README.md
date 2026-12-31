# Arte · Lote 9 · Asistencia y pago de actividad

Pedido de Diseño del 2026-12-31 en `memoria.md`, Área 11. Cinco PNG RGBA transparentes de 96×96 en `png/prioridad_1/`.

| Archivo | Motivo | Uso previsto |
|---|---|---|
| `icono_asistencia.png` | Calendario con alumno y palomita | Acceso a Asistencia |
| `icono_presente.png` | Alumno con palomita | Presente / entrada a tiempo |
| `icono_retardo.png` | Alumno con reloj | Entrada con retardo |
| `icono_falta.png` | Alumno con X | Falta |
| `icono_pago_actividad.png` | Mano, moneda y actividad completada | Pago de actividad |

Generados individualmente mediante image_gen integrado. Referencias: paleta de `arte/marca_edukdata/logo_edukdata_original.png` (marino, cian y naranja) y estilo ilustrado de `arte/lote_07/originales/icono_asignaturas.png`. Los códigos hexadecimales del prompt son aproximaciones visuales de la paleta; el fondo de prueba solicitado sí es exactamente `#0F1F42`.

`originales/` conserva las imágenes maestras sin modificar. Los PNG finales se exportan con remuestreo bicúbico a 96×96 RGBA. `manifest.json` registra nombres, tamaños y motivos; `prompts.json`, instrucciones y referencias; `comprobacion.json`, dimensiones, transparencia y tamaño en disco.

`catalogo.html` y `vista_conjunto.png` muestran los PNG finales a tamaño real sobre fondo claro y marino `#0F1F42`. Los estados se distinguen por símbolos (palomita, reloj y X), además de su color. Los iconos representan estados visuales: no definen horarios, reglas de retardo, ausencia ni pago. En particular, la imagen de Falta no significa que la ausencia de registro deba contarse como falta.

## Integración por Diseño

Agregar `RAIZ / "arte" / "lote_09" / "png"` a `ORIGENES` de `tools/art/png_a_lvgl.py`, convertir dentro del bloque de Diseño y enlazar los recursos en las pantallas aprobadas. Esta entrega de Arte no modifica firmware ni implementa la asistencia o los cobros.

Para reexportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_09/preparar.ps1`. Para comprobar y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_09/revisar.ps1`. La opción de ejecución se aplica solo al proceso del comando.

Pendiente de aprobación visual e integración por Diseño. Sin BUILD, carga ni validación en placa en este bloque.
