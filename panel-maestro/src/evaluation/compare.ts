/** Compara la evaluación del Panel con la carpeta `banco_escolar/` de la terminal. Módulo puro. */
import type { EvaluationData } from './types'

type Score = number | null
export type Value = number | Score[] | null
export type Choice = 'panel' | 'card' | 'skip'

export interface CardStudent { id: number; name: string; grade: number; ppm: Score[]; errores: Score[]; comprension: { trimestre: number; lectura: number; lic: Score[] }[]; [key: string]: unknown }
export interface Card {
  manifest: {
    velocidad: { mediciones: { fecha: string; trimestre: number }[]; [key: string]: unknown }
    dictados: { etiqueta: string; fecha: string; palabras: number; trimestre: number }[]
    [key: string]: unknown
  }
  /** `file` es el contenido tal cual de `alumnos/NN.json`, para no perder campos que el Panel no conoce. */
  students: { id: number; name: string; grade: number; path: string; file: Record<string, unknown> }[]
}

export interface Difference {
  key: string
  kind: 'speed' | 'dictation' | 'words' | 'reading'
  /** Alumno en el Panel y en la tarjeta (0 en `words`, que es de todo el grupo). */
  panelId: number
  cardId: number
  name: string
  trimester: number
  date: string
  /** Distingue dos registros del mismo día; en `reading` es el número de lectura. */
  nth: number
  panel: Value
  card: Value
  type: 'panel' | 'card' | 'conflict'
  /** De qué lado se borró. Queda como conflicto: nunca se decide solo. */
  deleted?: 'panel' | 'card'
}

const MAX_DATES = 64
const MAX_READINGS = 26

export const normalize = (name: string) => name.normalize('NFD').replace(/\p{Diacritic}/gu, '').toLowerCase().replace(/\s+/g, ' ').trim()

/** Ruta de `banco_escolar/` dentro de lo elegido: la del manifiesto menos profundo que no sea una copia. */
export function cardBase(paths: string[]): string {
  const manifest = paths.filter((p) => /(^|\/)manifiesto\.json$/.test(p) && !/(^|\/)respaldo\//.test(p)).sort((a, b) => a.split('/').length - b.split('/').length)[0]
  if (manifest === undefined) throw new Error('No encontré manifiesto.json. Elige la carpeta banco_escolar de la microSD.')
  return manifest.slice(0, -'manifiesto.json'.length)
}

export function parseCard(files: Record<string, string>): Card {
  const base = cardBase(Object.keys(files))
  if (base + 'respaldo/pendiente.json' in files) throw new Error('La terminal dejó un cambio a medias. Pon la tarjeta en la terminal, enciéndela una vez y vuelve a intentarlo.')
  const read = (name: string) => {
    if (!(base + name in files)) throw new Error(`Falta ${name} en la carpeta elegida.`)
    try { return JSON.parse(files[base + name]) }
    catch { throw new Error(`El archivo ${name} está dañado.`) }
  }
  const manifest = read('manifiesto.json')
  if (manifest?.version !== 1 || !Array.isArray(manifest.velocidad?.mediciones) || !Array.isArray(manifest.dictados)) throw new Error('manifiesto.json no tiene el formato de la terminal.')
  const list = read('alumnos.json')
  if (!Array.isArray(list)) throw new Error('alumnos.json no tiene el formato de la terminal.')
  const students = list.map((item: { id: number; nombre: string; grado: number }) => {
    const path = `alumnos/${String(item.id).padStart(2, '0')}.json`
    const file = read(path)
    if (file?.ppm?.length !== manifest.velocidad.mediciones.length || file.errores?.length !== manifest.dictados.length || !Array.isArray(file.comprension)) throw new Error(`${path} no coincide con el manifiesto.`)
    return { id: item.id, name: String(item.nombre), grade: item.grado, path, file }
  })
  return { manifest, students }
}

/** Empareja por nombre: los números pueden no coincidir. */
export function matchStudents(data: EvaluationData, card: Card) {
  const byName = new Map(card.students.map((s) => [normalize(s.name), s]))
  const pairs = data.students.flatMap((panel) => { const found = byName.get(normalize(panel.name)); return found ? [{ panel, card: found }] : [] })
  return {
    pairs,
    onlyPanel: data.students.filter((s) => !pairs.some((p) => p.panel === s)).map((s) => s.name),
    onlyCard: card.students.filter((s) => !pairs.some((p) => p.card === s)).map((s) => s.name),
  }
}

/** `fecha#n` para cada registro, contando los que comparten día. */
function slots(dates: string[]) {
  const seen: Record<string, number> = {}
  return dates.map((date) => `${date}#${(seen[date] = (seen[date] ?? 0) + 1)}`)
}

/** Sin capturar o 0, 0, 0 cuenta como lectura no realizada (igual que al exportar). */
const reading = (scores: Score[] | undefined): Score[] | null => (!scores || scores.every((v) => v === null || v === 0) ? null : [0, 1, 2].map((i) => scores[i] ?? null))

/** El registro del Panel dice que ese dato (o su columna) se quitó o se movió. */
function removedInPanel(data: EvaluationData, d: Pick<Difference, 'kind' | 'panelId' | 'trimester' | 'date' | 'nth'>) {
  return data.events.some((e) => {
    const mine = e.sid === d.panelId
    if (d.kind === 'reading') {
      if (e.kind === 'COMPREHENSION') return mine && e.d.del === true && e.item === `T${d.trimester}-${d.nth}`
      // Al quitar una lectura las siguientes se recorren: desde ese número puede faltar.
      const column = /^READING-T(\d)-(\d+)$/.exec(e.item ?? '')
      return e.kind === 'CALENDAR' && e.d.del === true && !!column && Number(column[1]) === d.trimester && Number(column[2]) <= d.nth
    }
    const item = d.kind === 'speed' ? 'SPEED' : 'DICTATION'
    if (e.date !== d.date) return false
    if (e.kind === 'CALENDAR') return e.item === item && (e.d.del === true || (typeof e.d.date === 'string' && e.d.date !== d.date))
    return mine && e.d.del === true && e.kind === (d.kind === 'speed' ? 'READING' : 'DICTATION')
  })
}

export function differences(data: EvaluationData, card: Card, known: Set<string> = new Set()): Difference[] {
  return compare(data, card, known).list
}

/** `same`: lo que hoy es igual en ambos lados. `gone`: lo que ya no está en ninguno. */
export function compare(data: EvaluationData, card: Card, known: Set<string> = new Set()) {
  const list: Difference[] = []
  const same: string[] = []
  const gone: string[] = []
  const panelSpeed = slots(data.speed.dates.map((d) => d.date))
  const cardSpeed = slots(card.manifest.velocidad.mediciones.map((d) => d.fecha))
  const panelDictation = slots(data.dictation.dates.map((d) => d.date))
  const cardDictation = slots(card.manifest.dictados.map((d) => d.fecha))
  const union = (a: string[], b: string[]) => [...new Set([...a, ...b])].sort()

  const add = (entry: Omit<Difference, 'key' | 'type'>) => {
    const key = `${entry.kind}|${entry.panelId}|${entry.trimester}|${entry.date}|${entry.nth}`
    if (entry.panel === null && entry.card === null) { gone.push(key); return }
    if (JSON.stringify(entry.panel) === JSON.stringify(entry.card)) { same.push(key); return }
    const deleted = entry.panel === null && (known.has(key) || removedInPanel(data, entry)) ? 'panel' as const
      : entry.card === null && known.has(key) ? 'card' as const : undefined
    const type = deleted ? 'conflict' : entry.card === null ? 'panel' : entry.panel === null ? 'card' : 'conflict'
    list.push({ ...entry, type, key, ...(deleted && { deleted }) })
  }

  for (const slot of union(panelDictation, cardDictation)) {
    const [date, nth] = slot.split('#')
    const mine = data.dictation.dates[panelDictation.indexOf(slot)]
    const theirs = card.manifest.dictados[cardDictation.indexOf(slot)]
    if (mine && theirs) add({ kind: 'words', panelId: 0, cardId: 0, name: 'Todo el grupo', trimester: mine.trimester, date, nth: Number(nth), panel: mine.words, card: theirs.palabras })
  }

  for (const { panel, card: other } of matchStudents(data, card).pairs) {
    const id = String(panel.id)
    const who = { panelId: panel.id, cardId: other.id, name: panel.name }
    const file = other.file as unknown as CardStudent
    for (const slot of union(panelSpeed, cardSpeed)) {
      const [date, nth] = slot.split('#')
      const mine = data.speed.dates[panelSpeed.indexOf(slot)]
      const position = cardSpeed.indexOf(slot)
      const value = mine ? data.speed.values[id]?.[mine.key] : undefined
      const theirs = position < 0 ? null : file.ppm[position] ?? null
      // Una marca «sin dato» puesta a propósito contra un valor de la tarjeta lo decide el maestro.
      if (value === null && theirs !== null) list.push({ ...who, key: `speed|${panel.id}|${mine.trimester}|${date}|${nth}`, kind: 'speed', trimester: mine.trimester, date, nth: Number(nth), panel: null, card: theirs, type: 'conflict' })
      else add({ ...who, kind: 'speed', trimester: mine?.trimester ?? card.manifest.velocidad.mediciones[position].trimestre, date, nth: Number(nth), panel: value ?? null, card: theirs })
    }
    for (const slot of union(panelDictation, cardDictation)) {
      const [date, nth] = slot.split('#')
      const mine = data.dictation.dates[panelDictation.indexOf(slot)]
      const position = cardDictation.indexOf(slot)
      add({ ...who, kind: 'dictation', trimester: mine?.trimester ?? card.manifest.dictados[position].trimestre, date, nth: Number(nth), panel: mine ? data.dictation.errors[id]?.[mine.key] ?? null : null, card: position < 0 ? null : file.errores[position] ?? null })
    }
    for (let t = 0; t < 3; t++) {
      const mine = data.comprehension.scores[id]?.[t] ?? []
      const theirs = file.comprension.filter((r) => r.trimestre === t + 1)
      for (const number of new Set([...mine.map((_, i) => i + 1), ...theirs.map((r) => r.lectura)])) {
        add({ ...who, kind: 'reading', trimester: t + 1, date: '', nth: number, panel: reading(mine[number - 1]), card: reading(theirs.find((r) => r.lectura === number)?.lic) })
      }
    }
  }
  list.sort((a, b) => a.trimester - b.trimester || a.kind.localeCompare(b.kind) || a.date.localeCompare(b.date) || a.nth - b.nth || a.panelId - b.panelId)
  return { list, same, gone }
}

export const defaultChoice = (d: Difference): Choice => (d.type === 'conflict' ? 'skip' : d.type)

/** Errores del 1.er trimestre; `null` si el alumno no tiene ninguno capturado. */
function firstTermErrors(card: Card, student: CardStudent) {
  const captured = card.manifest.dictados.flatMap((d, i) => { const errors = student.errores[i]; return d.trimestre === 1 && typeof errors === 'number' ? [errors] : [] })
  return captured.length ? captured.reduce((sum, errors) => sum + errors, 0) : null
}

/**
 * Recalcula la calificación de dictado del 1.er trimestre de todos, con la misma regla que la terminal
 * (`graded_words` en roster_store.cpp): la hoja de la escuela puede contar dictados que la tarjeta no
 * lista, así que el total es el que reproduce las calificaciones que ya estaban, más lo que cambió.
 */
function regradeDictation(before: Card, after: Card, changed: Set<string>) {
  const listed = (card: Card) => card.manifest.dictados.reduce((sum, d) => sum + (d.trimestre === 1 ? d.palabras : 0), 0)
  const of = (card: Card, id: number) => card.students.find((s) => s.id === id)!.file as unknown as CardStudent
  const graded = before.students.flatMap((s) => { const file = of(before, s.id); const grade = file.calificacion_dictado_t1; return typeof grade === 'number' ? [{ grade, errors: firstTermErrors(before, file) ?? 0 }] : [] })
  let extra = 0
  if (graded.length) {
    const start = listed(before)
    for (let words = start || 1; words <= start + 600; words++) {
      if (graded.every((g) => Math.abs((1000 * (words - g.errors)) / words - g.grade * 100) < 0.51)) { extra = words - start; break }
    }
  }
  const total = listed(after) + extra
  for (const s of after.students) {
    const file = of(after, s.id)
    const errors = firstTermErrors(after, file)
    let grade: number | null
    if (errors === null && firstTermErrors(before, of(before, s.id)) !== null) grade = null  // se borró lo capturado
    else if (errors === null && typeof file.calificacion_dictado_t1 !== 'number') continue
    else if (total <= 0 || (errors ?? 0) > total) continue
    else grade = Math.round((1000 * (total - (errors ?? 0))) / total) / 100
    if (file.calificacion_dictado_t1 === grade) continue
    file.calificacion_dictado_t1 = grade
    changed.add(s.path)
  }
}

/** Pone en la tarjeta los valores del Panel que se eligieron. Devuelve solo los archivos que cambian. */
export function updateCard(card: Card, chosen: Difference[], merged: EvaluationData): { files: Record<string, unknown>; skipped: string[] } {
  const next = structuredClone(card)
  const skipped: string[] = []
  const changed = new Set<string>()
  const file = (id: number) => next.students.find((s) => s.id === id)!.file as unknown as CardStudent
  const measurements = next.manifest.velocidad.mediciones
  const dictations = next.manifest.dictados

  /** Posición del registro en la tarjeta; si no está, lo crea y abre su hueco en todos los alumnos. */
  const place = <T extends { fecha: string }>(dates: T[], column: 'ppm' | 'errores', date: string, nth: number, entry: () => T) => {
    const found = slots(dates.map((d) => d.fecha)).indexOf(`${date}#${nth}`)
    if (found >= 0) return found
    if (dates.length >= MAX_DATES) return -1
    const after = dates.findIndex((d) => d.fecha > date)
    const at = after < 0 ? dates.length : after
    dates.splice(at, 0, entry())
    for (const s of next.students) { (s.file as unknown as CardStudent)[column].splice(at, 0, null); changed.add(s.path) }
    changed.add('manifiesto.json')
    return at
  }
  const panelDate = <T extends { date: string }>(dates: T[], d: Difference) => dates[slots(dates.map((x) => x.date)).indexOf(`${d.date}#${d.nth}`)]
  const mark = (id: number) => changed.add(next.students.find((s) => s.id === id)!.path)
  let regrade = false

  // Primero las palabras, para validar los errores contra el total que queda.
  for (const d of [...chosen].sort((a, b) => Number(b.kind === 'words') - Number(a.kind === 'words'))) {
    const label = `${d.name}, ${d.date || `lectura ${d.nth}`}`
    if (d.kind === 'words') {
      const at = slots(dictations.map((x) => x.fecha)).indexOf(`${d.date}#${d.nth}`)
      if (next.students.some((s) => ((s.file as unknown as CardStudent).errores[at] ?? 0) > (d.panel as number))) { skipped.push(`${label}: hay más errores que palabras`); continue }
      dictations[at].palabras = d.panel as number
      regrade ||= dictations[at].trimestre === 1
      changed.add('manifiesto.json')
    } else if (d.kind === 'speed') {
      const value = d.panel as number | null
      if (value !== null && (value < 1 || value > 400)) { skipped.push(`${label}: velocidad fuera de 1 a 400`); continue }
      const at = place(measurements, 'ppm', d.date, d.nth, () => ({ fecha: d.date, trimestre: d.trimester }))
      if (at < 0) { skipped.push(`${label}: la tarjeta ya no admite más fechas`); continue }
      file(d.cardId).ppm[at] = value
      mark(d.cardId)
    } else if (d.kind === 'dictation') {
      const mine = panelDate(merged.dictation.dates, d)
      const errors = d.panel as number | null
      const existing = dictations[slots(dictations.map((x) => x.fecha)).indexOf(`${d.date}#${d.nth}`)]
      if (errors !== null && errors > (existing?.palabras ?? mine.words)) { skipped.push(`${label}: hay más errores que palabras`); continue }
      const at = place(dictations, 'errores', d.date, d.nth, () => ({ etiqueta: `D-${d.date.slice(8)}${d.date.slice(5, 7)}`, fecha: d.date, palabras: mine.words, trimestre: d.trimester }))
      if (at < 0) { skipped.push(`${label}: la tarjeta ya no admite más dictados`); continue }
      file(d.cardId).errores[at] = errors
      mark(d.cardId)
      regrade ||= dictations[at].trimestre === 1
    } else {
      const readings = file(d.cardId).comprension
      const at = readings.findIndex((r) => r.trimestre === d.trimester && r.lectura === d.nth)
      const entry = { trimestre: d.trimester, lectura: d.nth, lic: d.panel as Score[] }
      if (d.panel === null) { if (at >= 0) readings.splice(at, 1) }
      else if (at >= 0) readings[at] = entry
      else if (readings.length >= MAX_READINGS) { skipped.push(`${label}: la tarjeta ya no admite más lecturas`); continue }
      else {
        const after = readings.findIndex((r) => r.trimestre * 100 + r.lectura > d.trimester * 100 + d.nth)
        readings.splice(after < 0 ? readings.length : after, 0, entry)
      }
      mark(d.cardId)
    }
  }
  if (regrade) regradeDictation(card, next, changed)
  const files: Record<string, unknown> = {}
  if (changed.has('manifiesto.json')) files['manifiesto.json'] = next.manifest
  for (const s of next.students) if (changed.has(s.path)) files[s.path] = s.file
  return { files, skipped }
}
