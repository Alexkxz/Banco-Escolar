# Arte · Lote 4 y complemento de transferencias

Entrega del 2026-12-17. Cuatro iconos del Lote 4 solicitado en `docs/ELEMENTOS_VISUALES.md`, más los dos recursos pendientes de transferencias pedidos en `memoria.md`.

| Archivo bajo `png/prioridad_1/` | Tamaño | Uso |
|---|---|---|
| `icono_modificar_datos.png` | 64×64 | Libreta y lápiz, menú del maestro |
| `icono_fluidez.png` | 72×72 | Cronómetro y libro, Fluidez |
| `icono_dictado.png` | 72×72 | Lápiz escribiendo, Dictado |
| `icono_comprension.png` | 72×72 | Libro y lupa, Comprensión |
| `icono_transferir.png` | 64×64 | Transferencia de Áureos entre alumnos |
| `icono_transfiriendo.png` | 96×96 | Flechas circulares para el estado de espera |

Generados con image_gen integrado usando `arte/lote_01/originales/icono_actividades.png` como referencia de estilo. `originales/` conserva las imágenes maestras sin modificar; los PNG finales se exportan a dimensiones exactas con alfa RGBA y remuestreo bicúbico.

`catalogo.html` muestra los recursos a tamaño real sobre fondos claro y oscuro y anima las flechas por CSS (respeta la preferencia de movimiento reducido). `vista_conjunto.png` es la revisión estática. `manifest.json`, `prompts.json` y `comprobacion.json` documentan archivos, instrucciones y comprobaciones.

## Flechas de transferencia

El tamaño de 96×96 se eligió a partir del espacio ocupado por el aro provisional de `src/ui/student/student_transfer_screen.cpp`, función `open_working()`. El icono de menú es de 64×64, conforme al pedido en memoria. Estos tamaños del complemento se entregan como propuesta compatible con la pantalla actual, pendiente de aprobación de Diseño.

Las flechas se entregan en un solo PNG; Diseño debe girar la imagen por código alrededor de su centro (48,48), con ciclo lineal continuo de 1100 ms como el aro actual. En LVGL 8, los ángulos de imagen usan décimas de grado (una vuelta = 3600). Usar un formato con alfa compatible con la rotación y medir el consumo al integrar. La rotación del catálogo es una demostración de escritorio, sin validación de rendimiento en la placa. No requiere una secuencia de fotogramas.

## Exportación y revisión

Volver a exportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_04/preparar.ps1`. Comprobar dimensiones/alfa y regenerar la lámina: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_04/revisar.ps1`. La opción de ejecución se aplica solo al proceso de ese comando.

Pendiente de aprobación visual e integración por Diseño. Esta entrega no cambia firmware ni realiza BUILD o carga.
