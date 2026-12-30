# Arte · Lote 8 · Iconos elegibles de asignatura

Pedido de Diseño del 2026-12-28, `memoria.md` Área 11. Dieciséis PNG RGBA de 64×64, solo blanco sobre transparencia, en `png/prioridad_1/`.

| Archivo | Tema sugerido |
|---|---|
| `asig_01_libro.png` | Español / Lectura |
| `asig_02_lapiz.png` | Escritura |
| `asig_03_calculadora.png` | Matemáticas |
| `asig_04_matraz.png` | Ciencias naturales |
| `asig_05_globo.png` | Geografía |
| `asig_06_reloj_arena.png` | Historia |
| `asig_07_balanza.png` | Formación cívica y ética |
| `asig_08_balon.png` | Educación física |
| `asig_09_paleta.png` | Artes |
| `asig_10_nota_musical.png` | Música |
| `asig_11_dialogo.png` | Inglés, diálogo con A |
| `asig_12_engranaje.png` | Tecnología |
| `asig_13_corazon.png` | Vida saludable |
| `asig_14_bombilla.png` | Proyectos |
| `asig_15_estrella.png` | Otra |
| `asig_16_hoja.png` | Medio ambiente |

Generados individualmente con image_gen integrado. Las primeras pruebas blancas tenían ruido en la transparencia y se descartaron. Los originales aceptados se generan en tinta azul marino sobre alfa limpio y se conservan sin modificar en `originales/`. Al exportar a 64×64 se normalizan los canales RGB a 255/255/255 y se conserva el alfa remuestreado; así los bordes tienen suavizado por transparencia y los píxeles visibles de los PNG finales son blanco puro. No hay fondo, contorno de otro color ni círculo dentro de los PNG finales.

`catalogo.html` muestra cada recurso a tamaño real, sobre círculo azul en tema claro/oscuro y sobre los ocho colores de `src/ui/teacher/evaluation_model.cpp`. Los círculos son exclusivamente de vista previa. En amarillo el blanco tiene contraste reducido: la paleta existente usa `on_vivid` oscuro y Diseño puede teñir el icono con ese valor. Los archivos se entregan blancos según el pedido.

`vista_conjunto.png` es la lámina clara/oscura sobre círculos azules de prueba. `manifest.json` registra archivos, tamaños y temas; `prompts.json`, instrucciones de generación; `comprobacion.json`, dimensiones, transparencia y bytes. El revisor también exige RGB blanco puro en todos los píxeles visibles.

## Integración por Diseño

Agregar el lote al convertidor `tools/art/png_a_lvgl.py` y definir la lista elegible de los 16 recursos. Guardar la identidad por el nombre estable del icono en JSON, según el aviso de Diseño, para permitir ampliar la lista. Diseño implementa `icon` en `EvalSubject`, la cuadrícula en Editar asignatura y el uso en tarjetas. Los prefijos 01–16 de los archivos organizan esta entrega y no obligan a guardar su posición como identidad.

## Exportación y revisión

Reexportar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_08/preparar.ps1`. Revisar: `powershell -NoProfile -ExecutionPolicy Bypass -File arte/lote_08/revisar.ps1`. La opción de ejecución solo afecta al proceso del comando.

Pendiente de aprobación visual e integración por Diseño; sin BUILD, carga ni validación en placa. No se programa el selector en este bloque de Arte.
