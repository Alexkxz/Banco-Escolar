# NFC y PN532

## Estado actual

`PN532_ENABLED = true` para la prueba NFC.2. El usuario confirmó el lector conectado al encabezado UART2, TX/RX cruzados, alimentación conectada y selectores del lector en modo UART. La lectura aún no se ha validado físicamente.

## Prueba UART/HSU

Adafruit PN532 1.3.4 usa su constructor `HardwareSerial` y HSU a 115200 baudios. En la Waveshare Rev. 1.2, el conector rotulado UART2 selecciona los pines UART0 físicos: GPIO43 es ESP_TXD y GPIO44 ESP_RXD; por eso el firmware usa `Serial0` con RX=44/TX=43, no `Serial2`. `Serial` queda en USB Serial/JTAG con `ARDUINO_USB_CDC_ON_BOOT=1`.

El CH422G EXIO5 (`USB_SEL`) se fija a LOW para conectar el USB nativo; HIGH selecciona el camino CAN. El firmware actual no inicializa CAN/TWAI, así que durante esta prueba ese camino queda indisponible. La tarjeta solo aporta UID: esta prueba lo presenta en pantalla y consola; no abre sesiones ni modifica cuentas, saldos o movimientos.

## Consideraciones

- El constructor HSU de Adafruit llama `pinMode()` para RESET incluso cuando recibe `-1`. La copia local de Adafruit PN532 1.3.4 omite ese `pinMode()` si RESET no está conectado, evitando el pin inválido 255.
- Mantener la construcción del lector dentro de la tarea habilitada; no crear el objeto globalmente.

La prueba no verifica por sí misma niveles eléctricos ni el modo del módulo; esos estados se toman del reporte del usuario. No conecta el PN532 a I²C ni usa GPIO43/44 como SDA/SCL.
