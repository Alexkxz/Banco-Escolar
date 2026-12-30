"""Convierte los PNG de arte/lote_*/png a imagenes LVGL (RGB565 + alfa) para la terminal.

Uso:  python -I tools/art/png_a_lvgl.py
Genera src/ui/art/art_images.cpp y art_images.h. Cada imagen se llama art_<nombre del archivo>.
Formato LV_IMG_CF_TRUE_COLOR_ALPHA con LV_COLOR_DEPTH 16: 3 bytes por pixel (color bajo, color alto, alfa).
"""
import pathlib
import sys

from PIL import Image

RAIZ = pathlib.Path(__file__).resolve().parents[2]
ORIGENES = [RAIZ / "arte" / "lote_01" / "png", RAIZ / "arte" / "lote_02" / "png", RAIZ / "arte" / "lote_03" / "png", RAIZ / "arte" / "lote_04" / "png", RAIZ / "arte" / "lote_05" / "png", RAIZ / "arte" / "lote_06" / "png", RAIZ / "arte" / "lote_07" / "png", RAIZ / "arte" / "lote_08" / "png", RAIZ / "arte" / "marca_edukdata" / "png"]
DESTINO = RAIZ / "src" / "ui" / "art"


def convertir(ruta):
    imagen = Image.open(ruta).convert("RGBA")
    ancho, alto = imagen.size
    datos = bytearray()
    for r, g, b, a in imagen.getdata():
        color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        datos += bytes((color & 0xFF, color >> 8, a))
    return ancho, alto, bytes(datos)


def main():
    archivos = sorted(f for o in ORIGENES for f in o.glob("prioridad_*/*.png"))
    if not archivos:
        sys.exit("No hay PNG en " + str(ORIGENES))
    DESTINO.mkdir(parents=True, exist_ok=True)
    cabecera = ['#pragma once', '', '// GENERADO por tools/art/png_a_lvgl.py desde arte/lote_*/png. No editar a mano.',
                '#include "lvgl.h"', '', 'namespace banco_ui {', 'namespace art {', '']
    cuerpo = ['// GENERADO por tools/art/png_a_lvgl.py. No editar a mano.', '#include "art_images.h"', '',
              'namespace banco_ui {', 'namespace art {', 'namespace {', '']
    total = 0
    definiciones = []
    for ruta in archivos:
        nombre = ruta.stem
        ancho, alto, datos = convertir(ruta)
        total += len(datos)
        lineas = []
        for i in range(0, len(datos), 24):
            lineas.append("    " + ",".join("0x%02X" % b for b in datos[i:i + 24]) + ",")
        cuerpo.append("const uint8_t %s_data[] = {" % nombre)
        cuerpo += lineas
        cuerpo += ["};", ""]
        definiciones.append("const lv_img_dsc_t %s = {{LV_IMG_CF_TRUE_COLOR_ALPHA, 0, 0, %d, %d}, %d, %s_data};"
                            % (nombre, ancho, alto, len(datos), nombre))
        cabecera.append("extern const lv_img_dsc_t %s; // %dx%d" % (nombre, ancho, alto))
    cuerpo += ["} // namespace", ""] + definiciones + ["", "} // namespace art", "} // namespace banco_ui", ""]
    cabecera += ["", "} // namespace art", "} // namespace banco_ui", ""]
    (DESTINO / "art_images.h").write_text("\n".join(cabecera), encoding="utf-8")
    (DESTINO / "art_images.cpp").write_text("\n".join(cuerpo), encoding="utf-8")
    print("%d imagenes, %d bytes" % (len(archivos), total))


main()
