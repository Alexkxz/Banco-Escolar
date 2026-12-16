# Arte · Lote 2 · Banco Escolar

Siete iconos solicitados por Diseño en `docs/ELEMENTOS_VISUALES.md` (2026-12-15). Generados mediante image_gen integrado usando `arte/lote_01/originales/icono_actividades.png` como referencia de estilo.

| Archivo | Tamaño | Uso |
|---|---|---|
| `png/prioridad_1/icono_configuracion.png` | 64×64 | Engrane, menú maestro |
| `png/prioridad_1/icono_actualizaciones.png` | 64×64 | Nube y descarga, menú maestro |
| `png/prioridad_1/icono_desarrollo.png` | 64×64 | Pantalla y cámara, captura USB |
| `png/prioridad_2/icono_campana.png` | 48×48 | Avisos; sin punto rojo ni contador |
| `png/prioridad_2/icono_candado.png` | 64×64 | Bloqueos y claves |
| `png/prioridad_2/icono_advertencia.png` | 64×64 | Triángulo de aviso |
| `png/prioridad_2/icono_salir.png` | 40×40 | Puerta y flecha, destinado al botón rojo |

`originales/` conserva las imágenes maestras. Los PNG finales se exportan a las dimensiones exactas con alfa RGBA y remuestreo bicúbico. `manifest.json` registra nombres y tamaños; `prompts.json` conserva las instrucciones completas. `catalogo.html` y `vista_conjunto.png` muestran los PNG a tamaño real en tema claro y oscuro; `comprobacion.json` registra dimensiones y transparencia.

Para volver a exportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_02/preparar.ps1`. Para comprobar y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_02/revisar.ps1`. La opción de ejecución se aplica solo a ese proceso.

Pendiente de aprobación visual del usuario e integración por Diseño. Sin validación en placa. Diseño debe elegir el formato LVGL y medir Flash/RAM al integrar. Los símbolos dinámicos y versiones grises corresponden al código.
