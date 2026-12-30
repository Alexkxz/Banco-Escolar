# Arte · Lote 7 · Inicio de Evaluación

Pedido de Diseño del 2026-12-28, `memoria.md` Área 11. Dos PNG RGBA de 64×64 en `png/prioridad_1/`:

| Archivo | Código | Uso |
|---|---|---|
| `icono_campos_formativos.png` | CFO | Rompecabezas de áreas del conocimiento |
| `icono_asignaturas.png` | ASG | Libros de asignaturas |

Generados con image_gen integrado y referencia de estilo de `arte/lote_06/originales/icono_evaluacion.png`. Originales conservados sin modificar; exportación bicúbica RGBA a tamaños exactos. Catálogo y lámina muestran los PNG finales a tamaño real sobre temas claro y oscuro.

Incluye `manifest.json`, `prompts.json`, `comprobacion.json`, `catalogo.html`, `vista_conjunto.png`, y scripts `preparar.ps1` / `revisar.ps1`.

Diseño agrega la carpeta del lote al convertidor `tools/art/png_a_lvgl.py`, enlaza CFO/ASG en `add_badge_mark` de `src/ui/shared/ui_theme.cpp` y usa las imágenes en `hub_card` de `teacher_eval_basic_screens.cpp`. Arte no modifica esos archivos.

Reexportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_07/preparar.ps1`. Revisar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_07/revisar.ps1`. La opción de ejecución se aplica solo al proceso del comando.

Pendiente de aprobación visual, integración por Diseño y validación en placa. Sin BUILD ni carga en este bloque.
