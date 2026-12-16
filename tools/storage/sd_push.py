#!/usr/bin/env python
"""Copia archivos de la PC a la microSD por el USB nativo (sin sacar la tarjeta).

Uso:  python tools/storage/sd_push.py [--port COM4] [carpeta_origen]
Por omisión sube datos_sd/ (cuyo contenido empieza en banco_escolar/...).
Cada archivo se envía como `SD PUSH <bytes> <crc32> <ruta>` + bytes crudos; el
firmware verifica el CRC, escribe de forma atómica y lo relee para confirmar.
No toca archivos de la tarjeta que no estén en la carpeta de origen.
"""
import argparse
import sys
import time
import zlib
from pathlib import Path

import serial


CHUNK = 64


def wait_for(ser, needle, timeout):
    end = time.time() + timeout
    buffer = ""
    while time.time() < end:
        data = ser.read(512)
        if data:
            buffer += data.decode("utf-8", "replace")
            for line in buffer.splitlines():
                if needle in line or "[PUSH] FALLO" in line:
                    return line
    return None


def wait_plus(ser, timeout):
    end = time.time() + timeout
    while time.time() < end:
        # read(n) espera el tiempo completo si llegan menos de n bytes: pedir solo lo que hay.
        data = ser.read(ser.in_waiting or 1)
        if b"+" in data:
            return True
    return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", default="COM4")
    parser.add_argument("source", nargs="?", default=str(Path(__file__).resolve().parents[2] / "datos_sd"))
    args = parser.parse_args()
    root = Path(args.source)
    files = sorted(p for p in root.rglob("*") if p.is_file())
    if not files:
        print("No hay archivos para subir en", root)
        return 1
    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = 460800
    ser.timeout = 0.2
    ser.dtr = False
    ser.rts = False
    failed = 0
    try:
        ser.open()
        time.sleep(0.5)
        ser.reset_input_buffer()
        for path in files:
            rel = path.relative_to(root).as_posix()
            data = path.read_bytes()
            crc = zlib.crc32(data) & 0xFFFFFFFF
            ser.write(f"SD PUSH {len(data)} {crc:08X} {rel}\n".encode())
            ser.flush()
            ready = wait_for(ser, "[PUSH] LISTO", 5)
            if not ready or "FALLO" in ready:
                print(f"FALLO {rel}: {ready or 'sin respuesta del firmware'}")
                failed += 1
                continue
            # Control de flujo: el firmware responde '+' por cada bloque completo de CHUNK bytes
            # (el búfer del USB nativo es de 256 B). El último bloque parcial no se confirma.
            ok_send = True
            for offset in range(0, len(data), CHUNK):
                block = data[offset:offset + CHUNK]
                ser.write(block)
                ser.flush()
                if len(block) == CHUNK:
                    if not wait_plus(ser, 3):
                        print(f"FALLO {rel}: sin confirmación del bloque en {offset}")
                        ok_send = False
                        break
            if not ok_send:
                failed += 1
                time.sleep(6)  # deja que el firmware agote su espera y se libere
                ser.reset_input_buffer()
                continue
            result = wait_for(ser, "[PUSH] OK", 15)
            if result and "[PUSH] OK" in result:
                print(result.strip())
            else:
                print(f"FALLO {rel}: {result or 'sin confirmación'}")
                failed += 1
    finally:
        ser.close()
    print(f"\n{len(files) - failed}/{len(files)} archivos subidos y verificados.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
