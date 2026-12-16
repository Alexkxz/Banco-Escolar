# Arte · Lote 3 · Banco Escolar

Tres avatares de 128×128 PNG con transparencia, según el pedido de Diseño en `docs/ELEMENTOS_VISUALES.md` (2026-12-15).

| Archivo | Recurso |
|---|---|
| `png/prioridad_1/avatar_alumna_128.png` | Alumna de primaria con el uniforme y estilo del avatar existente |
| `png/prioridad_1/avatar_alumno_128.png` | Copia exacta del `avatar_generico_128.png` del Lote 1 |
| `png/prioridad_1/avatar_maestro_128.png` | Docente adulto amable con lentes y libro |

Alumna y maestro generados con image_gen integrado usando `arte/lote_01/originales/avatar_generico_128.png` como referencia. El alumno se conserva sin regenerar ni remuestrear; su original en este lote también es de 128×128. Los otros originales se conservan a la resolución del generador y se exportan a 128×128 mediante remuestreo bicúbico RGBA.

`catalogo.html` y `vista_conjunto.png` muestran los tres recursos a tamaño real sobre fondos claro y oscuro. `manifest.json`, `prompts.json` y `comprobacion.json` documentan archivos, generación y comprobaciones.

Para volver a exportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_03/preparar.ps1`. Para comprobar y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_03/revisar.ps1`. La opción de ejecución se aplica solo a ese proceso.

Diseño dibuja los marcos por código e integra los recursos. La selección por alumno depende de un campo opcional explícito aportado por el Área 10; no se deduce del nombre. Estos avatares son ilustraciones genéricas, no retratos de personas reales. Pendiente de aprobación visual e integración; sin validación en placa.
