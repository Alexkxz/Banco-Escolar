# Arte · Lote 1 · Banco Escolar

Recursos solicitados por Diseño en `docs/ELEMENTOS_VISUALES.md` (2026-12-15).

- `png/prioridad_1/`: moneda en 32/48/96 px, alcancía y menús de alumno/maestro.
- `png/prioridad_2/`: ocho medallas, avatar genérico y acceso.
- `png/prioridad_3/`: configuración.
- `originales/`: imágenes maestras generadas, conservadas sin modificar.
- `manifest.json`: nombres, tamaños, descripciones y vínculo con los originales.
- `prompts.json`: instrucciones de generación, mediante la herramienta integrada image_gen.
- `catalogo.html`: revisión local en tamaño real sobre fondos claro y oscuro; abrir en un navegador.
- `preparar.ps1`: exportación reproducible de originales a tamaños finales con alfa RGBA y remuestreo bicúbico.
- `vista_conjunto.png`: lámina de revisión con los PNG finales sobre ambos fondos.
- `comprobacion.json`: dimensiones, píxeles transparentes y tamaño en disco de cada PNG final.

Para volver a exportar en Windows: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_01/preparar.ps1`. Para comprobar la entrega y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_01/revisar.ps1`. La opción de ejecución se aplica solo al proceso de ese comando.

Los generadores producen originales de mayor resolución; los PNG finales se exportan a las dimensiones exactas pedidas. La moneda se deriva del logo existente. No se incluyen animaciones ni versiones bloqueadas: Diseño las resuelve por código.

Medallas: 01 primer ahorro; 02 lector constante; 03 cero errores; 04 buen compañero; 05 puntual; 06 gran meta; 07 ahorrador estrella; 08 súper lector. Son motivos gráficos; no definen reglas para otorgar logros.

Entrega pendiente de aprobación visual del usuario e integración por Diseño. No validada en hardware. Antes de integrar, Diseño debe elegir la codificación LVGL y medir Flash/RAM: el tamaño PNG en disco no representa el consumo de la imagen decodificada.
