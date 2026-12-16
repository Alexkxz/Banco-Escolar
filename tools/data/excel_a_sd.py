#!/usr/bin/env python3
"""Convierte el Excel de seguimiento en los JSON que leerá la terminal desde la microSD.

Uso:  python -I tools/data/excel_a_sd.py "docs/<archivo>.xlsx" [--salida datos_sd]
Solo usa la biblioteca estándar. La salida contiene datos personales: no subirla a git.
"""
import argparse
import json
import re
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

M = "{http://schemas.openxmlformats.org/spreadsheetml/2006/main}"
R = "{http://schemas.openxmlformats.org/officeDocument/2006/relationships}"
CICLO_INICIO = 2026  # septiembre-diciembre; enero-julio es el año siguiente


def col_num(letras):
    n = 0
    for ch in letras:
        n = n * 26 + ord(ch) - 64
    return n


def leer_libro(ruta):
    """{hoja: {(fila, columna): texto}} con los valores guardados por Excel."""
    with zipfile.ZipFile(ruta) as z:
        compartidas = [
            "".join(t.text or "" for t in si.iter(M + "t"))
            for si in ET.fromstring(z.read("xl/sharedStrings.xml"))
        ]
        rels = {r.get("Id"): r.get("Target")
                for r in ET.fromstring(z.read("xl/_rels/workbook.xml.rels"))}
        libro = {}
        for hoja in ET.fromstring(z.read("xl/workbook.xml")).find(M + "sheets"):
            destino = rels[hoja.get(R + "id")].lstrip("/")
            if not destino.startswith("xl/"):
                destino = "xl/" + destino
            celdas = {}
            for c in ET.fromstring(z.read(destino)).iter(M + "c"):
                v = c.find(M + "v")
                if v is None or v.text is None:
                    continue
                texto = compartidas[int(v.text)] if c.get("t") == "s" else v.text
                if texto.strip() == "":
                    continue
                letras, fila = re.match(r"([A-Z]+)(\d+)", c.get("r")).groups()
                celdas[(int(fila), col_num(letras))] = texto.strip()
            libro[hoja.get("name")] = celdas
    return libro


def numero(texto, donde, avisos, minimo=0, maximo=None):
    """None si está vacío, es '-' o no es un número válido."""
    if texto is None or texto == "-":
        return None
    try:
        n = float(texto)
    except ValueError:
        avisos.append(f"{donde}: valor no numérico, se deja sin dato")
        return None
    if n < minimo or (maximo is not None and n > maximo):
        avisos.append(f"{donde}: valor {n:g} fuera de rango, se deja sin dato")
        return None
    return int(n) if n == int(n) else n


def filas_alumno(celdas, col_nombre, alumnos):
    """{id: fila}, emparejando por nombre para no cruzar datos entre hojas."""
    por_nombre = {a["nombre"]: a["id"] for a in alumnos}
    filas = {}
    for (fila, col), texto in celdas.items():
        if col == col_nombre and texto in por_nombre:
            if por_nombre[texto] in filas:
                raise ValueError(f"alumno repetido en la fila {fila}")
            filas[por_nombre[texto]] = fila
    faltan = [a["id"] for a in alumnos if a["id"] not in filas]
    if faltan:
        raise ValueError(f"faltan alumnos en una hoja (números {faltan})")
    return filas


def fechas(dias):
    """Fecha ISO por columna: el mes avanza cuando el día disminuye (ciclo desde septiembre)."""
    mes, anterior, salida = 9, 0, []
    for dia in dias:
        if dia is None:
            salida.append(None)
            continue
        if dia < anterior:
            mes = mes % 12 + 1
        anterior = dia
        anio = CICLO_INICIO if mes >= 9 else CICLO_INICIO + 1
        salida.append(f"{anio}-{mes:02d}-{dia:02d}")
    return salida


def convertir(libro):
    avisos = []

    hoja = libro["DATOS DE ALUMNOS"]
    alumnos = []
    for fila in sorted({f for f, _ in hoja}):
        if hoja.get((fila, 1), "").isdigit():
            alumnos.append({"id": int(hoja[(fila, 1)]), "grado": int(hoja[(fila, 2)]),
                            "nombre": hoja[(fila, 3)]})
    if len({a["id"] for a in alumnos}) != len(alumnos) or \
            len({a["nombre"] for a in alumnos}) != len(alumnos):
        raise ValueError("número o nombre de alumno repetido")
    detalle = {a["id"]: {"id": a["id"]} for a in alumnos}

    # Velocidad lectora: fechas en la fila 3, desde la columna D (4).
    vel = libro["VELOCIDAD LECTORA"]
    cols_v = [c for c in range(4, col_num("AS") + 1) if (3, c) in vel]
    fechas_v = fechas([int(float(vel[(3, c)])) for c in cols_v])
    trimestre_v = [1 if c <= col_num("M") else 2 if c <= col_num("AE") else 3 for c in cols_v]
    for aid, fila in filas_alumno(vel, 3, alumnos).items():
        detalle[aid]["ppm"] = [
            numero(vel.get((fila, c)), f"velocidad, alumno {aid}, {f}", avisos, 0, 400)
            for c, f in zip(cols_v, fechas_v)]
    cortes = {}
    for grado in sorted({a["grado"] for a in alumnos}):
        columna = col_num("AZ") + grado  # tabla BA19:BF25, una columna por grado
        # El Excel guarda el primer valor de "Se acerca" (fila 21) y el último de
        # "Se acerca" y de "Estándar" (filas 23 y 25). Se publica el primer valor
        # de cada nivel: menor que el 1.º = requiere apoyo; mayor que el último = avanzado.
        cortes[str(grado)] = {
            "cerca_del_estandar_desde": int(vel[(21, columna)]),
            "estandar_desde": int(vel[(23, columna)]) + 1,
            "avanzado_desde": int(vel[(25, columna)]) + 1,
        }

    # Dictados: etiqueta "Dn-día" en la fila 3 y palabras en la fila 4.
    dic = libro["DICTADOS DE ORACIONES"]
    cols_d = [c for c in range(4, col_num("AQ") + 1) if (3, c) in dic]
    etiquetas = [dic[(3, c)] for c in cols_d]
    # "D3-25" es el dictado 3 del día 25; "EX12" es el examen del día 12.
    coincidencias = [re.search(r"(?:-|^EX)(\d+)$", e) for e in etiquetas]
    dias = [int(m.group(1)) if m else None for m in coincidencias]
    dictados = [
        {"etiqueta": e, "fecha": f, "palabras": int(float(dic[(4, c)])),
         "trimestre": 1 if c <= col_num("N") else 2 if c <= col_num("AC") else 3}
        for c, e, f in zip(cols_d, etiquetas, fechas(dias))]
    for aid, fila in filas_alumno(dic, 3, alumnos).items():
        detalle[aid]["errores"] = [
            numero(dic.get((fila, c)), f"dictado, alumno {aid}, {d['etiqueta']}", avisos,
                   0, d["palabras"])
            for c, d in zip(cols_d, dictados)]
        nota = numero(dic.get((fila, col_num("AV"))), f"calificación, alumno {aid}", avisos, 0, 10)
        detalle[aid]["calificacion_dictado_t1"] = None if nota is None else round(nota, 2)

    # Comprensión lectora: grupos de tres columnas (literal, inferencial, crítica).
    lec = libro["LECTURAS"]
    bloques = [(1, col_num("C"), 8), (2, col_num("AE"), 9), (3, col_num("BJ"), 9)]
    for aid, fila in filas_alumno(lec, 2, alumnos).items():
        comprension = []
        for trimestre, inicio, total in bloques:
            for i in range(total):
                lic = [numero(lec.get((fila, inicio + 3 * i + k)),
                              f"comprensión, alumno {aid}, T{trimestre} lectura {i + 1}",
                              avisos, 0, 3)
                       for k in range(3)]
                # Regla confirmada: 0,0,0 = lectura no realizada, no se publica.
                if any(v is not None for v in lic) and lic != [0, 0, 0]:
                    comprension.append({"trimestre": trimestre, "lectura": i + 1, "lic": lic})
        detalle[aid]["comprension"] = comprension

    # Se publican solo las fechas que ya tienen algún dato capturado.
    def recortar(campo, columnas):
        usados = [i for i in range(len(columnas))
                  if any(d[campo][i] is not None for d in detalle.values())]
        for d in detalle.values():
            d[campo] = [d[campo][i] for i in usados]
        return [columnas[i] for i in usados]

    velocidad = recortar("ppm", [{"fecha": f, "trimestre": t}
                                 for f, t in zip(fechas_v, trimestre_v)])
    dictados = recortar("errores", dictados)

    manifiesto = {
        "version": 1,
        "ciclo": f"{CICLO_INICIO}-{CICLO_INICIO + 1}",
        "alumnos": len(alumnos),
        "velocidad": {"mediciones": velocidad, "niveles_ppm_por_grado": cortes},
        "dictados": dictados,
    }
    return manifiesto, alumnos, detalle, avisos


def escribir(ruta, datos):
    ruta.parent.mkdir(parents=True, exist_ok=True)
    ruta.write_text(json.dumps(datos, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("excel", type=Path)
    parser.add_argument("--salida", type=Path, default=Path("datos_sd"))
    args = parser.parse_args()

    manifiesto, alumnos, detalle, avisos = convertir(leer_libro(args.excel))
    base = args.salida / "banco_escolar"
    escribir(base / "manifiesto.json", manifiesto)
    escribir(base / "alumnos.json", alumnos)
    for aid, datos in detalle.items():
        escribir(base / "alumnos" / f"{aid:02d}.json", datos)

    print(f"Alumnos: {len(alumnos)}")
    print(f"Mediciones de velocidad: {len(manifiesto['velocidad']['mediciones'])}")
    print(f"Dictados: {len(manifiesto['dictados'])}")
    for d in manifiesto["dictados"]:
        print(f"  {d['etiqueta']}: {d['fecha'] or 'sin fecha'} (trimestre {d['trimestre']})")
    for campo, nombre in (("ppm", "velocidad"), ("errores", "dictado")):
        huecos = sum(v is None for d in detalle.values() for v in d[campo])
        print(f"Huecos en {nombre}: {huecos}")
    ceros = sum(c["lic"] == [0, 0, 0] for d in detalle.values() for c in d["comprension"])
    print(f"Lecturas con 0,0,0 que quedaron publicadas (debe ser 0): {ceros}")
    print(f"Avisos: {len(avisos)}")
    for aviso in avisos:
        print("  " + aviso)
    print(f"Escrito en: {base}")


if __name__ == "__main__":
    sys.exit(main())
