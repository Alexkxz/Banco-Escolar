# Vista previa LVGL aislada

Este perfil compila una interfaz de diseño para la Waveshare ESP32-S3-Touch-LCD-7
Rev. 1.2, a 800 × 480. La franja superior identifica siempre la pantalla con el texto
**PREVISUALIZACIÓN — SIN AUTENTICACIÓN REAL**.

## Compilar

Desde la raíz del repositorio:

```powershell
pio run -c platformio.preview.ini -e esp32-s3-devkitc-1
```

El artefacto se genera en `.pio/ui-preview/esp32-s3-devkitc-1/firmware.bin`, separado
del firmware normal. El perfil solo incluye `tools/display/preview_main.cpp`, los módulos
`src/ui/`, el adaptador de display y las fuentes del preview. No incluye `src/main.cpp`,
PN532, OTA ni gestores de almacenamiento.

## Recorrido

La bienvenida ofrece estados NFC ilustrativos y un acceso por nombre/PIN. **Ver estado
visual** cambia mensajes marcados como DEMO VISUAL; no consulta un lector ni autoriza
acceso. Los nombres del selector son ejemplos. El teclado no valida credenciales y nunca
abre una sesión real.

Usa **Anterior** y **Siguiente** para recorrer Bienvenida, Login, PIN, Menú Maestro,
Gestión de Cuentas, Tarjetas NFC, Finanzas, Actualizaciones OTA, Almacenamiento y
Configuración. Las acciones financieras, de NFC, OTA, cuentas y mantenimiento permanecen
desconectadas o deshabilitadas.

Para revisar la apariencia en la terminal es necesario cargar el binario del preview con
autorización explícita. Para volver al firmware normal, compila y carga el perfil principal
de `platformio.ini` después de autorizar esa carga.
