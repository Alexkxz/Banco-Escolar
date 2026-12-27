#!/usr/bin/env python3
"""Capture N frames in a row and save them as contact sheets (6 frames each).

Meant to watch an animation or a sequence of touches: start it, then use the
terminal. Frames are kept in memory (no BMP per frame) and written as sheets in
PNG, converted to JPEG with Windows' System.Drawing when available. The port is
released on every exit path; a running listener (ESCUCHAR_CAPTURAS.bat) is
asked to close first.
"""

from __future__ import annotations

import argparse
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from diag1_escuchar import find_port, open_port, stop_running_copy  # noqa: E402
from diag1_receiver import CaptureError, receive_capture  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PER_SHEET = 6
COLUMNS = 2
RGB_TABLE = [bytes(((v >> 11) << 3 | (v >> 13), ((v >> 5) & 63) << 2 | ((v >> 5) & 63) >> 4,
                    (v & 31) << 3 | (v & 31) >> 2)) for v in range(65536)]


def rgb_rows(image: bytes, width: int, height: int):
    values = struct.unpack(f"<{width * height}H", image)
    for y in range(height):
        yield b"".join([RGB_TABLE[v] for v in values[y * width:(y + 1) * width]])


def write_png(path: Path, rows: list[bytes], width: int, height: int) -> None:
    def chunk(kind: bytes, data: bytes) -> bytes:
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
    raw = b"".join(b"\x00" + row for row in rows)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
           chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
    path.write_bytes(png)


def build_sheet(frames: list[bytes], width: int, height: int, path: Path) -> None:
    rows_of_frames = (len(frames) + COLUMNS - 1) // COLUMNS
    sheet_w, sheet_h = width * COLUMNS, height * rows_of_frames
    blank = b"\xff\x00\xff" * width  # magenta where there is no frame
    rows = [b""] * sheet_h
    for index in range(rows_of_frames * COLUMNS):
        row0, col = divmod(index, COLUMNS)
        lines = list(rgb_rows(frames[index], width, height)) if index < len(frames) else [blank] * height
        for y, line in enumerate(lines):
            rows[row0 * height + y] += line
    write_png(path, rows, sheet_w, sheet_h)


def to_jpeg(png: Path) -> Path:
    jpeg = png.with_suffix(".jpg")
    script = ("Add-Type -AssemblyName System.Drawing; "
              f"$i=[System.Drawing.Image]::FromFile('{png}'); $i.Save('{jpeg}',[System.Drawing.Imaging.ImageFormat]::Jpeg); $i.Dispose()")
    try:
        subprocess.run(["powershell", "-NoProfile", "-Command", script], check=True, capture_output=True, timeout=60)
        png.unlink()
        return jpeg
    except (OSError, subprocess.SubprocessError):
        return png


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cuadros", type=int, default=6, help="Cuántas capturas seguidas (por defecto 6)")
    parser.add_argument("--intervalo", type=float, default=0.0,
                        help="Segundos mínimos entre el inicio de dos capturas (0 = lo más rápido posible)")
    parser.add_argument("--nombre", default="rafaga", help="Texto para el nombre de las hojas")
    parser.add_argument("--port", help="Puerto COM; por defecto el USB nativo de la terminal")
    parser.add_argument("--salida", type=Path, default=ROOT / "capturas_terminal" / "historial")
    args = parser.parse_args()
    if not 1 <= args.cuadros <= 60:
        parser.error("--cuadros debe estar entre 1 y 60")

    import serial
    from serial.tools import list_ports
    stop_running_copy()
    name = args.port or find_port(list_ports)
    if name is None:
        print("No encuentro la terminal por USB nativo.")
        return 1
    args.salida.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime("%Y%m%d_%H%M%S")
    frames: list[bytes] = []
    times: list[float] = []
    size = [800, 480]
    connection = open_port(serial, name)
    try:
        t0 = time.monotonic()
        for number in range(1, args.cuadros + 1):
            started = time.monotonic()

            def sink(image: bytes, width: int, height: int) -> None:
                frames.append(image)
                size[:] = [width, height]
                times.append(time.monotonic() - t0)

            try:
                receive_capture(connection, "request", args.salida, timeout=20, metrics={}, baud=460800,
                                image_sink=sink)
            except CaptureError as error:
                print(f"Cuadro {number} falló: {error}")
                continue
            print(f"Cuadro {number}/{args.cuadros} a los {times[-1]:.2f} s")
            wait = args.intervalo - (time.monotonic() - started)
            if wait > 0 and number < args.cuadros:
                time.sleep(wait)
    except KeyboardInterrupt:
        print("Interrumpido; guardo lo capturado.")
    finally:
        connection.close()
    if not frames:
        print("No se recibió ningún cuadro.")
        return 1
    total = times[-1]
    print(f"{len(frames)} cuadros en {total:.2f} s ({total / max(1, len(frames) - 1) if len(frames) > 1 else total:.2f} s por cuadro)")
    for first in range(0, len(frames), PER_SHEET):
        group = frames[first:first + PER_SHEET]
        png = args.salida / f"{stamp}_{args.nombre}_hoja{first // PER_SHEET + 1}.png"
        build_sheet(group, size[0], size[1], png)
        print("Hoja:", to_jpeg(png))
        print("Tiempos (s):", ", ".join(f"{t:.2f}" for t in times[first:first + PER_SHEET]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
