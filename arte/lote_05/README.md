# Arte · Lote 5 · Bienvenida, estados y resultados

Pedido de Diseño del 2026-12-17 en `memoria.md`, Área 11. Entrega de 11 PNG transparentes RGBA bajo `png/prioridad_1/`.

| Archivo | Tamaño | Uso |
|---|---|---|
| `estado_nfc_activo.png` | 24×24 | Lector NFC disponible |
| `estado_nfc_sin_conexion.png` | 24×24 | Lector NFC sin conexión; tachado |
| `estado_wifi_activo.png` | 24×24 | Wi-Fi conectado |
| `estado_wifi_sin_conexion.png` | 24×24 | Wi-Fi desconectado; tachado |
| `estado_microsd_activa.png` | 24×24 | microSD montada |
| `estado_microsd_sin_conexion.png` | 24×24 | microSD sin conexión o desmontada; X |
| `marca_banco_28.png` | 28×28 | Moneda B para franja superior azul marino |
| `bienvenida_alumno_160.png` | 160×160 | Alumno ficticio con alcancía, bienvenida |
| `transferencia_listo_96.png` | 96×96 | Resultado exitoso |
| `transferencia_error_96.png` | 96×96 | Resultado no realizado |
| `icono_eliminar_24.png` | 24×24 | Bote de basura para Eliminar actividad |

Diez recursos generados mediante image_gen integrado con referencias de estilo del Lote 1. La marca reutiliza el original de `moneda_aureo.png` del Lote 1 y se exporta a 28×28 para conservar la identidad. Originales conservados en `originales/`; exportación bicúbica RGBA a los tamaños exactos solicitados. `prompts.json` conserva instrucciones y procedencia; `manifest.json`, nombres, tamaños y usos.

Corrección del 2026-12-17: microSD activa sin agujero ni sombra circular en el centro. El manifiesto usa `originales/estado_microsd_activa_v2.png`; el original anterior se conserva como historial. `correcciones.json` guarda la instrucción de edición. El PNG final mantiene su nombre y tamaño de 24×24.

`catalogo.html` y `vista_conjunto.png` muestran cada recurso a tamaño real en ambos temas. Los estados desconectados tienen una marca de forma (tachado o X), además de color. Las versiones activas no determinan disponibilidad real: Diseño debe seleccionar la imagen con el estado de los servicios.

## Pendiente externo: foto del alumno 1

La foto real del alumno con número de lista 1 sigue pendiente del Área 10, según el pedido. No se entrega una foto inventada ni se usa la ilustración de bienvenida como sustituto de identidad. El alumno de bienvenida es ficticio y genérico.

## Integración por Diseño

Agregar `RAIZ / "arte" / "lote_05" / "png"` a `ORIGENES` de `tools/art/png_a_lvgl.py`, y después ejecutar el convertidor dentro del bloque de Diseño. La herramienta inspeccionada actualmente enumera hasta el Lote 4. Arte entrega los PNG y no modifica ni regenera fuentes del firmware.

Con el formato actual RGB565 + alfa (3 bytes por píxel), los 11 recursos suman 146544 bytes de datos de imagen antes de cabeceras/alineación; es una estimación por dimensiones, no una medición de RAM/Flash en la placa. Comprobar consumo, contraste y lectura de los iconos de 24 px al integrar.

Volver a exportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_05/preparar.ps1`. Comprobar y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_05/revisar.ps1`. La opción de ejecución solo afecta al proceso de ese comando.

`comprobacion.json` registra dimensiones, transparencia y bytes en disco de los PNG. Pendiente de aprobación visual e integración por Diseño; sin BUILD, carga ni validación en placa.
