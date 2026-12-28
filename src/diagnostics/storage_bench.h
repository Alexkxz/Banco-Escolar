#pragma once

// `STORAGE BENCH`: compara flash interna (LittleFS) y microSD con datos SINTÉTICOS.
// No toca las cuentas reales: usa /bench_banco (flash) y bench_banco/ (SD) y los borra.
void storage_bench_run();

// `STORAGE INFO`: SOLO LECTURA. Tamaño y líneas de los archivos reales, espacio libre y tiempo real de leer saldos.
void storage_info_run();
