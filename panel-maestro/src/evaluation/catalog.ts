/** Formato de la terminal (`src/services/evaluation_store.cpp`). Módulo puro: sin React ni almacenamiento. */
import type { Catalog, Rubric, Subject } from './types'

export const DIR = 'banco_escolar/evaluacion'
export const MAX_SUBJECTS = 40
export const MAX_RUBRICS = 12
export const MAX_FIELDS = 8
/** Bytes UTF-8 que caben en la terminal (sin el fin de cadena). */
export const NAME_BYTES = 31
export const FIELD_BYTES = 39
export const bytes = (text: string) => new TextEncoder().encode(text).length

export const colors = [
  ['Rojo', '#dc2626'], ['Azul', '#2563eb'], ['Verde', '#15803d'], ['Amarillo', '#facc15'],
  ['Morado', '#7c3aed'], ['Turquesa', '#0e7490'], ['Rosa', '#db2777'], ['Gris', '#475569'],
] as const
/** Texto o icono sobre el color: el amarillo necesita tinta oscura. */
export const onColor = (color: number) => (color === 3 ? '#1f2937' : '#ffffff')

/** Mismo orden que la lista de la terminal. */
export const icons = ['libro', 'lapiz', 'calculadora', 'matraz', 'globo', 'reloj_arena', 'balanza', 'balon', 'paleta', 'nota_musical', 'dialogo', 'engranaje', 'corazon', 'bombilla', 'estrella', 'hoja']

export const kinds: Record<string, string> = {
  '': 'Sin vínculo', fluidez: 'Fluidez lectora', dictado: 'Dictado', comprension: 'Comprensión lectora', operaciones: 'Operaciones básicas', tablas: 'Tablas de multiplicar',
}

export const emptyCatalog = (): Catalog => ({ next: 1, subjects: [] })
export const percentSum = (rubrics: Rubric[]) => rubrics.reduce((sum, r) => sum + r.percent, 0)

/** Lo que se escribe en la tarjeta: nombre de archivo (dentro de `evaluacion/`) -> contenido. */
export function catalogFiles(catalog: Catalog): Record<string, unknown> {
  const files: Record<string, unknown> = { 'indice.json': { v: 1, sig: catalog.next, asig: [...catalog.subjects.map((s) => s.id), ...(catalog.unread ?? [])] } }
  for (const s of catalog.subjects) {
    files[`asig_${s.id}.json`] = {
      v: 2, id: s.id, nombre: s.name, color: s.color, ...(s.icon ? { icono: s.icon } : {}), campos: s.fields,
      trim: s.trimesters.map((list) => list.map((r) => ({ n: r.name, p: r.percent, c: r.color, ...(r.kind ? { k: r.kind } : {}) }))),
    }
  }
  return files
}

type Json = Record<string, unknown>
const object = (value: unknown): Json => (value && typeof value === 'object' && !Array.isArray(value) ? value as Json : {})
const list = (value: unknown): unknown[] => (Array.isArray(value) ? value : [])
const text = (value: unknown) => (typeof value === 'string' ? value : '')
const integer = (value: unknown, max: number) => (typeof value === 'number' && Number.isInteger(value) && value >= 0 ? Math.min(value, max) : 0)

const rubrics = (value: unknown): Rubric[] => list(value).slice(0, MAX_RUBRICS).map((item) => {
  const r = object(item)
  const color = integer(r.c, 255)
  return { name: text(r.n), percent: integer(r.p, 100), color: color < colors.length ? color : 0, kind: text(r.k) in kinds ? text(r.k) : '' }
})

/** Lee los archivos de la tarjeta igual que la terminal: el índice manda y un archivo dañado se omite. */
export function readCatalog(files: Record<string, string>): { catalog: Catalog; skipped: number[] } {
  const parse = (name: string): Json | null => {
    try { return name in files ? object(JSON.parse(files[name])) : null }
    catch { return null }
  }
  const index = parse('indice.json')
  if (!index || !Array.isArray(index.asig)) throw new Error('Falta indice.json o está dañado. Elige los archivos de la carpeta banco_escolar/evaluacion.')
  const catalog: Catalog = { next: integer(index.sig, 65535) || 1, subjects: [] }
  const skipped: number[] = []
  for (const entry of index.asig.slice(0, MAX_SUBJECTS)) {
    const id = integer(entry, 65535)
    if (!id) continue
    const file = parse(`asig_${id}.json`)
    if (!file || !text(file.nombre)) { skipped.push(id); continue }
    const trimesters = Array.isArray(file.trim) ? file.trim : [file.rubros]
    const color = integer(file.color, 255)
    const subject: Subject = {
      id, name: text(file.nombre), color: color < colors.length ? color : 0,
      icon: icons.includes(text(file.icono)) ? text(file.icono) : '',
      fields: list(file.campos).map(text).filter(Boolean).slice(0, MAX_FIELDS),
      trimesters: [0, 1, 2].map((t) => rubrics(trimesters[t])),
    }
    catalog.subjects.push(subject)
    catalog.next = Math.max(catalog.next, id + 1)
  }
  // Los ids que no se pudieron leer siguen en el índice, igual que hace la terminal.
  if (skipped.length) catalog.unread = skipped
  for (const id of skipped) catalog.next = Math.max(catalog.next, id + 1)
  return { catalog, skipped }
}
