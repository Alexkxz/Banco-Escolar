"""Prepara las variantes del logo eduKdata para la terminal a partir de arte/marca_edukdata/logo_edukdata_original.png.

El original (entregado por el usuario) trae franjas de color en los bordes y la tinta azul marino se pierde sobre fondo
oscuro. Este script: (1) lleva cada pixel al color mas cercano de la paleta (marino, celeste, naranja) para quitar las
franjas, conservando el alfa; (2) genera la version para FONDO CLARO (colores originales) y para FONDO OSCURO (el marino
pasa a blanco); (3) recorta la marca (solo el icono, sin la palabra) para la franja superior.
Uso: python tools/art/preparar_edukdata.py   (despues: python tools/art/png_a_lvgl.py)
"""
import pathlib
from PIL import Image

RAIZ = pathlib.Path(__file__).resolve().parents[2]
ORIGEN = RAIZ / "arte" / "marca_edukdata" / "logo_edukdata_original.png"
DESTINO = RAIZ / "arte" / "marca_edukdata" / "png" / "prioridad_1"
MARINO = (3, 24, 66)
CELESTE = (0, 172, 228)
NARANJA = (252, 126, 0)
BLANCO = (255, 255, 255)
PALETA = (MARINO, CELESTE, NARANJA)


def limpiar(imagen, oscuro):
    salida = Image.new("RGBA", imagen.size)
    datos = []
    for r, g, b, a in imagen.getdata():
        if a == 0:
            datos.append((0, 0, 0, 0))
            continue
        color = min(PALETA, key=lambda c: (c[0] - r) ** 2 + (c[1] - g) ** 2 + (c[2] - b) ** 2)
        if oscuro and color == MARINO:
            color = BLANCO
        datos.append(color + (a,))
    salida.putdata(datos)
    return salida


def reducir(imagen, alto):
    ancho = max(1, round(imagen.width * alto / imagen.height))
    return imagen.convert("RGBa").resize((ancho, alto), Image.LANCZOS).convert("RGBA")


def main():
    original = Image.open(ORIGEN).convert("RGBA")
    DESTINO.mkdir(parents=True, exist_ok=True)
    caja = original.getchannel("A").getbbox()
    original = original.crop(caja)  # sin margen transparente
    marca_caja = original.getchannel("A").crop((0, 0, 500 - caja[0], original.height)).getbbox()
    for oscuro, sufijo in ((False, "fondo_claro"), (True, "fondo_oscuro")):
        limpio = limpiar(original, oscuro)
        reducir(limpio, 64).save(DESTINO / ("logo_edukdata_%s.png" % sufijo))
    marca = limpiar(original, True).crop(marca_caja)
    reducir(marca, 34).save(DESTINO / "marca_edukdata_34.png")
    # Pantalla de arranque (fondo celeste claro): la marca sola y la palabra sola, con los colores originales.
    claro = limpiar(original, False)
    solido = claro.getchannel("A").point(lambda v: 255 if v > 100 else 0)
    marca_claro = claro.crop(solido.crop((0, 0, 500 - caja[0], original.height)).getbbox())
    reducir(marca_claro, 118).save(DESTINO / "arranque_marca_edukdata.png")
    caja_palabra = solido.crop((500 - caja[0], 0, original.width, original.height)).getbbox()
    palabra = claro.crop((caja_palabra[0] + 500 - caja[0], caja_palabra[1], caja_palabra[2] + 500 - caja[0], caja_palabra[3]))
    reducir(palabra, 62).save(DESTINO / "arranque_palabra_edukdata.png")
    for ruta in sorted(DESTINO.glob("*.png")):
        print(ruta.name, Image.open(ruta).size)


if __name__ == "__main__":
    main()
