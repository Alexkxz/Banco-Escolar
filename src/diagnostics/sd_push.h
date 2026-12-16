#pragma once

// `SD PUSH <bytes> <crc32 hex> <ruta>`: recibe `bytes` crudos por el puerto serie USB,
// verifica el CRC32 y los escribe en la microSD bajo banco_escolar/ (reemplazo atómico).
void sd_push_receive(const char *arguments);
