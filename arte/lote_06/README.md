# Arte · Lote 6 · Evaluación y Respaldos

Pedido de Diseño del 2026-12-24 en `memoria.md`, Área 11. Dos iconos PNG RGBA transparentes de 64×64, organizados en `png/prioridad_1/`.

| Archivo | Uso |
|---|---|
| `icono_evaluacion.png` | Libreta de calificaciones y palomita, menú del maestro página 2, código EVA |
| `icono_respaldos.png` | Disco con escudo y flecha circular, tarjeta Respaldos de Configuración, código RES |

Generados mediante image_gen integrado, con `arte/lote_02/originales/icono_configuracion.png` como referencia de estilo. Originales conservados en `originales/`; exportación RGBA con remuestreo bicúbico a 64×64.

`catalogo.html` y `vista_conjunto.png` muestran los iconos a tamaño real sobre fondo claro y oscuro. `manifest.json` registra los nombres y tamaños; `prompts.json`, instrucciones y referencias; `comprobacion.json`, dimensiones, transparencia y tamaño en disco.

## Integración por Diseño

Agregar `RAIZ / "arte" / "lote_06" / "png"` a `ORIGENES` en `tools/art/png_a_lvgl.py`. Convertir los PNG y enlazar EVA/RES con `art::icono_evaluacion` y `art::icono_respaldos` en `add_badge_mark` de `src/ui/shared/ui_theme.cpp`, conforme al pedido. Los cambios de integración pertenecen al bloque de Diseño.

Para exportar de nuevo: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_06/preparar.ps1`. Para comprobar y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_06/revisar.ps1`. La opción de ejecución solo afecta al proceso del comando.

Pendiente de aprobación visual e integración por Diseño. Sin BUILD, carga ni validación en placa en este bloque de Arte.
