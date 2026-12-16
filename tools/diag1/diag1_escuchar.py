#!/usr/bin/env python3
"""Wait for captures started with the terminal's "Foto" button and save them.

The serial port is released on every exit path, and the program closes itself
after a while without captures. "--detener" asks a running copy to close, so a
firmware upload never finds the port busy.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
STATE_DIR = Path(os.environ.get("LOCALAPPDATA", str(Path.home()))) / "BancoEscolar-DIAG1"
RUNNING_FILE = STATE_DIR / "escuchando.lock"
LOG_FILE = STATE_DIR / "escucha.log"
STOP_FILE = STATE_DIR / "detener"
USB_ID = (0x303A, 0x1001)  # ESP32-S3 native USB.
MAX_SESSION_SECONDS = 2 * 60 * 60
RECONNECT_SECONDS = 60
META_WAIT_SECONDS = 10.0


def stop_running_copy(wait_seconds: float = 25.0) -> None:
    """Ask the listener to close and wait until it has released the port."""
    if not RUNNING_FILE.exists():
        return
    STOP_FILE.touch()
    deadline = time.monotonic() + wait_seconds
    while RUNNING_FILE.exists() and time.monotonic() < deadline:
        time.sleep(0.2)
    # A leftover file means the window was killed; Windows already freed the port.
    RUNNING_FILE.unlink(missing_ok=True)
    STOP_FILE.unlink(missing_ok=True)


def say(message: str) -> None:
    """Show a message and keep it in the log, to diagnose failures afterwards."""
    print(message)
    try:
        STATE_DIR.mkdir(parents=True, exist_ok=True)
        with LOG_FILE.open("a", encoding="utf-8") as log:
            log.write(f"{time.strftime('%Y-%m-%d %H:%M:%S')} {message}\n")
    except OSError:
        pass


def add_page_name(path: Path, status: str) -> Path:
    """The preview sends "PAGINA <name>"; put that name in the file name."""
    match = re.fullmatch(r"PAGINA (\w+)", status.strip())
    if match is None:
        return path
    return path.rename(path.with_name(f"{path.stem}-{match[1]}{path.suffix}"))


def find_port(list_ports) -> str | None:
    for port in list_ports.comports():
        if (port.vid, port.pid) == USB_ID:
            return port.device
    return None


def open_port(serial, port_name: str):
    connection = serial.Serial(port=None, baudrate=460800, timeout=0.2, write_timeout=2)
    connection.port = port_name
    connection.dtr = False
    connection.rts = False
    connection.open()
    connection.reset_input_buffer()
    return connection


def listen(args) -> int:
    import serial
    from serial.tools import list_ports
    from diag1_receiver import CaptureError, receive_capture

    port_name = args.port or find_port(list_ports)
    if port_name is None:
        say("No encuentro la terminal. Conecta el cable en el puerto USB (no UART).")
        return 1
    try:
        connection = open_port(serial, port_name)
    except (OSError, serial.SerialException):
        say(f"El puerto {port_name} está ocupado. ¿Ya hay otra ventana escuchando, "
              "un monitor serie o una carga en curso?")
        return 1

    STATE_DIR.mkdir(parents=True, exist_ok=True)
    STOP_FILE.unlink(missing_ok=True)
    RUNNING_FILE.write_text(str(os.getpid()), encoding="ascii")
    started = last_capture = time.monotonic()
    saved = 0
    say(f"Escuchando en {port_name}. Presiona \"Foto\" en la terminal.")
    say(f"Se guardan en: {args.output}")
    say(f"Se cierra solo tras {args.inactividad:g} minutos sin capturas. Para salir antes: Ctrl+C.")
    try:
        while True:
            if STOP_FILE.exists():
                say("Cerrando: se pidió liberar el puerto.")
                return 0
            now = time.monotonic()
            if now - last_capture >= args.inactividad * 60:
                say("Cerrando por inactividad.")
                return 0
            if now - started >= MAX_SESSION_SECONDS:
                say("Cerrando: se cumplió el tiempo máximo de la sesión.")
                return 0

            metrics: dict = {}
            try:
                if connection.in_waiting == 0:
                    time.sleep(0.05)
                    continue
                path = receive_capture(connection, "listen", args.output,
                                       timeout=META_WAIT_SECONDS, metrics=metrics, baud=460800)
                path = add_page_name(path, metrics.get("device_status", ""))
                saved += 1
                last_capture = time.monotonic()
                say(f"Captura {saved} guardada: {path.name}")
            except CaptureError as error:
                # Log text alone also wakes us up: only report real captures.
                if metrics.get("capture_id") is not None:
                    say(f"Una captura falló, vuelve a presionar \"Foto\". ({error})")
            except (OSError, serial.SerialException):
                say("Se perdió la conexión; intento reconectar...")
                connection.close()
                connection = None
                deadline = time.monotonic() + RECONNECT_SECONDS
                while connection is None:
                    if time.monotonic() >= deadline or STOP_FILE.exists():
                        say("Cerrando: la terminal no volvió.")
                        return 1
                    time.sleep(1)
                    try:
                        name = args.port or find_port(list_ports)
                        if name is not None:
                            connection = open_port(serial, name)
                    except (OSError, serial.SerialException):
                        pass
                say("Conectado de nuevo.")
    except KeyboardInterrupt:
        say("Cerrando.")
        return 0
    finally:
        if connection is not None:
            connection.close()
        RUNNING_FILE.unlink(missing_ok=True)
        STOP_FILE.unlink(missing_ok=True)
        say(f"Puerto liberado. Capturas guardadas en esta sesión: {saved}.")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="Puerto COM; por defecto el USB nativo de la terminal")
    parser.add_argument("--output", type=Path, default=ROOT / "capturas_terminal")
    parser.add_argument("--inactividad", type=float, default=10.0, help="Minutos sin capturas antes de cerrar")
    parser.add_argument("--detener", action="store_true", help="Cierra la ventana que esté escuchando")
    args = parser.parse_args()
    if args.detener:
        stop_running_copy()
        return 0
    return listen(args)


if __name__ == "__main__":
    sys.exit(main())
