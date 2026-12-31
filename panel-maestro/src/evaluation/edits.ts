/** Única vía para modificar la evaluación: cada cambio queda anotado con fecha, origen y versión. */
import { emptyCatalog } from './catalog'
import type { Card, Difference } from './compare'
import { updateEvaluation } from './store'
import type { ChangeEvent, EvaluationData, Catalog, Grade, GradePart, LearningGroup, Subject, TrimesterGrades, Values } from './types'

const DEVICE_KEY = 'panel-device-id'
function deviceId() {
  let id = localStorage.getItem(DEVICE_KEY)
  if (!id) { id = `P-${Math.random().toString(36).slice(2, 8)}`; localStorage.setItem(DEVICE_KEY, id) }
  return id
}

type Entry = Pick<ChangeEvent, 'sid' | 'kind' | 'date' | 'item' | 'd'>

function record(draft: EvaluationData, entry: Entry, existed: boolean) {
  const same = draft.events.filter((e) => e.sid === entry.sid && e.kind === entry.kind && e.date === entry.date && e.item === entry.item)
  const base = same.at(-1)?.ver ?? (existed ? 1 : 0)
  const dev = deviceId()
  draft.events.push({ v: 1, op: `${dev}-${String(draft.events.length + 1).padStart(6, '0')}`, dev, ...entry, at: Math.floor(Date.now() / 1000), origin: 'PANEL', ver: base + 1, base })
}

function put(values: Values, key: string, value: number | null) {
  const before = values[key] ?? null
  if (before === value) return null
  if (value === null) delete values[key]
  else values[key] = value
  return { existed: before !== null }
}
const del = { del: true }

export function setSpeed(id: string, key: string, ppm: number | null) {
  updateEvaluation((draft) => {
    const values = (draft.speed.values[id] ??= {})
    const change = put(values, key, ppm)
    // Vaciar la celda también quita la marca «sin dato».
    if (ppm === null) delete values[key]
    const date = draft.speed.dates.find((d) => d.key === key)!.date
    if (change) record(draft, { sid: Number(id), kind: 'READING', date, item: null, d: ppm === null ? del : { ppm } }, change.existed)
  })
}

/** «-» o «/»: ese día no hubo medición. Queda marcado y no entra en ningún cálculo. */
export function setSpeedMissing(id: string, key: string) {
  updateEvaluation((draft) => {
    const values = (draft.speed.values[id] ??= {})
    const had = typeof values[key] === 'number'
    values[key] = null
    const date = draft.speed.dates.find((d) => d.key === key)!.date
    if (had) record(draft, { sid: Number(id), kind: 'READING', date, item: null, d: del }, true)
  })
}

export function setDictation(id: string, key: string, errors: number | null) {
  updateEvaluation((draft) => {
    const change = put((draft.dictation.errors[id] ??= {}), key, errors)
    const { date, words } = draft.dictation.dates.find((d) => d.key === key)!
    if (change) record(draft, { sid: Number(id), kind: 'DICTATION', date, item: null, d: errors === null ? del : { total_words: words, correct_words: words - errors } }, change.existed)
  })
}

/** `trimester` 0-2, `reading` base 0, `aspect` 0 literal, 1 inferencial, 2 crítica. */
export function setReading(id: string, trimester: number, reading: number, aspect: number, score: number | null) {
  updateEvaluation((draft) => {
    const all = (draft.comprehension.scores[id] ??= draft.comprehension.readings.map((n) => Array.from({ length: n }, () => [null, null, null])))
    const row = all[trimester][reading]
    if (row[aspect] === score) return
    const existed = row.some((v) => v !== null)
    row[aspect] = score
    const d = row.every((v) => v === null) ? del : { scores: { L: row[0], I: row[1], C: row[2] }, denominators: { L: 3, I: 3, C: 3 } }
    record(draft, { sid: Number(id), kind: 'COMPREHENSION', date: null, item: `T${trimester + 1}-${reading + 1}`, d }, existed)
  })
}

export function setLearning(trimester: number, group: string, id: string, key: string, score: number | null) {
  updateEvaluation((draft) => {
    const change = put((draft.learning[trimester].find((g) => g.key === group)!.values[id] ??= {}), key, score)
    const enrolled = draft.grades[trimester].enrolled
    if (change && score !== null && !enrolled.includes(id)) enrolled.push(id)
    if (change) record(draft, { sid: Number(id), kind: 'LEARNING', date: null, item: `T${trimester + 1}-${group}-${key}`, d: score === null ? del : { score } }, change.existed)
  })
}

/** `kind` GRADE_INPUT: `key` es la columna de captura; EXTRA: `key` es el campo formativo. */
export function setGradeValue(kind: 'GRADE_INPUT' | 'EXTRA', trimester: number, id: string, key: string, value: number | null) {
  updateEvaluation((draft) => {
    const grades = draft.grades[trimester]
    const table = kind === 'EXTRA' ? grades.extra : grades.inputs
    const change = put((table[id] ??= {}), key, value)
    if (!change) return
    if (value !== null && !grades.enrolled.includes(id)) grades.enrolled.push(id)
    record(draft, { sid: Number(id), kind, date: null, item: `T${trimester + 1}-${key}`, d: value === null ? del : { value } }, change.existed)
  })
}

export function setMath(section: 'progress' | 'operations' | 'tables', id: string, key: string, value: number | null) {
  updateEvaluation((draft) => {
    const change = put((draft.math[section].values[id] ??= {}), key, value)
    if (change) record(draft, { sid: Number(id), kind: 'MATH', date: null, item: `${section}-${key}`, d: value === null ? del : { value } }, change.existed)
  })
}

/** Nombre o fecha que el maestro le pone a una lectura; vale para todo el grupo (`sid` 0). */
export function setReadingTitle(trimester: number, reading: number, title: string) {
  updateEvaluation((draft) => {
    const key = `${trimester + 1}-${reading + 1}`
    const titles = (draft.comprehension.titles ??= {})
    const before = titles[key] ?? ''
    if (before === title) return
    if (title) titles[key] = title
    else delete titles[key]
    record(draft, { sid: 0, kind: 'READING_TITLE', date: null, item: `T${key}`, d: title ? { title } : del }, before !== '')
  })
}

export function addReading(trimester: number, title: string) {
  updateEvaluation((draft) => {
    const number = ++draft.comprehension.readings[trimester]
    for (const scores of Object.values(draft.comprehension.scores)) scores[trimester].push([null, null, null])
    const key = `${trimester + 1}-${number}`
    if (title) (draft.comprehension.titles ??= {})[key] = title
    record(draft, { sid: 0, kind: 'CALENDAR', date: null, item: `READING-T${key}`, d: { title } }, false)
  })
}

/** Inserta por fecha; `x` es la posición que usa la proyección de velocidad. */
export function addSpeedDate(trimester: number, date: string) {
  updateEvaluation((draft) => { insertSpeedDate(draft, trimester, date) })
}

function insertSpeedDate(draft: EvaluationData, trimester: number, date: string) {
    const dates = draft.speed.dates
    const found = dates.findIndex((d) => d.date > date)
    const at = found < 0 ? dates.length : found
    const before = dates[at - 1]?.x ?? 0
    const x = found < 0 ? before + 1 : (before + dates[at].x) / 2
    const [, month, day] = date.split('-').map(Number)
    const name = new Date(2000, month - 1, 1).toLocaleDateString('es-MX', { month: 'long' })
    const added = { key: newKey(date), trimester: trimester + 1, month: name, label: `${day} ${name.slice(0, 3)}`, x, date }
    dates.splice(at, 0, added)
    record(draft, { sid: 0, kind: 'CALENDAR', date, item: 'SPEED', d: { trimester: trimester + 1 } }, false)
    return added
}

/** Misma etiqueta que la terminal: D-DDMM. */
export function addDictation(trimester: number, date: string, words: number) {
  updateEvaluation((draft) => { insertDictation(draft, trimester, date, words) })
}

function insertDictation(draft: EvaluationData, trimester: number, date: string, words: number) {
  const dates = draft.dictation.dates
  const found = dates.findIndex((d) => d.date > date)
  const added = { key: newKey(date), trimester: trimester + 1, label: `D-${date.slice(8)}${date.slice(5, 7)}`, words, date }
  dates.splice(found < 0 ? dates.length : found, 0, added)
  record(draft, { sid: 0, kind: 'CALENDAR', date, item: 'DICTATION', d: { total_words: words, trimester: trimester + 1 } }, false)
  return added
}

/** Copia al Panel los valores de la tarjeta que se eligieron. Se guarda todo junto o nada. */
export function applyFromCard(chosen: Difference[], card: Card) {
  updateEvaluation((draft) => { mergeFromCard(draft, chosen, card) })
}

/** Lo mismo sobre una copia, sin guardar: sirve para preparar lo que se envía a la terminal. */
export function mergeFromCard(draft: EvaluationData, chosen: Difference[], card: Card) {
    const nthOf = <T extends { date: string }>(dates: T[], d: Difference) => dates.filter((x) => x.date === d.date)[d.nth - 1]
    for (const d of chosen) {
      const id = String(d.panelId)
      if (d.kind === 'words') {
        const date = nthOf(draft.dictation.dates, d)!
        date.words = d.card as number
        record(draft, { sid: 0, kind: 'CALENDAR', date: d.date, item: 'DICTATION', d: { total_words: date.words } }, true)
      } else if (d.kind === 'speed') {
        const date = nthOf(draft.speed.dates, d) ?? insertSpeedDate(draft, d.trimester - 1, d.date)
        const change = put((draft.speed.values[id] ??= {}), date.key, d.card as number | null)
        if (change) record(draft, { sid: d.panelId, kind: 'READING', date: d.date, item: null, d: d.card === null ? del : { ppm: d.card } }, change.existed)
      } else if (d.kind === 'dictation' && d.card === null) {
        const date = nthOf(draft.dictation.dates, d)!
        const change = put((draft.dictation.errors[id] ??= {}), date.key, null)
        if (change) record(draft, { sid: d.panelId, kind: 'DICTATION', date: d.date, item: null, d: del }, change.existed)
      } else if (d.kind === 'dictation') {
        const words = card.manifest.dictados.filter((x) => x.fecha === d.date)[d.nth - 1].palabras
        const date = nthOf(draft.dictation.dates, d) ?? insertDictation(draft, d.trimester - 1, d.date, words)
        const change = put((draft.dictation.errors[id] ??= {}), date.key, d.card as number)
        if (change) record(draft, { sid: d.panelId, kind: 'DICTATION', date: d.date, item: null, d: { total_words: date.words, correct_words: date.words - (d.card as number) } }, change.existed)
      } else {
        const t = d.trimester - 1
        const empty = () => [null, null, null] as (number | null)[]
        while (draft.comprehension.readings[t] < d.nth) {
          draft.comprehension.readings[t]++
          for (const scores of Object.values(draft.comprehension.scores)) scores[t].push(empty())
        }
        const all = (draft.comprehension.scores[id] ??= draft.comprehension.readings.map((n) => Array.from({ length: n }, empty)))
        const lic = d.card as (number | null)[] | null
        all[t][d.nth - 1] = lic ? [...lic] : empty()
        record(draft, { sid: d.panelId, kind: 'COMPREHENSION', date: null, item: `T${d.trimester}-${d.nth}`, d: lic ? { scores: { L: lic[0], I: lic[1], C: lic[2] }, denominators: { L: 3, I: 3, C: 3 } } : del }, d.panel !== null)
      }
    }
}

const newKey = (date: string) => `n-${date}-${Math.random().toString(36).slice(2, 7)}`
const monthName = (date: string) => new Date(2000, Number(date.slice(5, 7)) - 1, 1).toLocaleDateString('es-MX', { month: 'long' })
const byDate = (a: { date: string }, b: { date: string }) => a.date.localeCompare(b.date)

export function editSpeedDate(key: string, date: string) {
  updateEvaluation((draft) => {
    const entry = draft.speed.dates.find((d) => d.key === key)!
    if (entry.date === date) return
    const before = entry.date
    Object.assign(entry, { date, month: monthName(date), label: `${Number(date.slice(8))} ${monthName(date).slice(0, 3)}` })
    const at = draft.speed.dates.indexOf(entry)
    draft.speed.dates.sort(byDate)
    const to = draft.speed.dates.indexOf(entry)
    if (to !== at) {
      const previous = draft.speed.dates[to - 1]?.x ?? 0
      const next = draft.speed.dates[to + 1]?.x
      entry.x = next === undefined ? previous + 1 : (previous + next) / 2
    }
    record(draft, { sid: 0, kind: 'CALENDAR', date: before, item: 'SPEED', d: { date } }, true)
  })
}

export function editDictation(key: string, date: string, words: number) {
  updateEvaluation((draft) => {
    const entry = draft.dictation.dates.find((d) => d.key === key)!
    if (entry.date === date && entry.words === words) return
    const before = entry.date
    if (before !== date) entry.label = `D-${date.slice(8)}${date.slice(5, 7)}`
    Object.assign(entry, { date, words })
    draft.dictation.dates.sort(byDate)
    record(draft, { sid: 0, kind: 'CALENDAR', date: before, item: 'DICTATION', d: { date, total_words: words } }, true)
  })
}

/** Quita la columna y lo capturado en ella. */
export function removeSpeedDate(key: string) {
  updateEvaluation((draft) => {
    const { date } = draft.speed.dates.find((d) => d.key === key)!
    draft.speed.dates = draft.speed.dates.filter((d) => d.key !== key)
    for (const values of Object.values(draft.speed.values)) delete values[key]
    record(draft, { sid: 0, kind: 'CALENDAR', date, item: 'SPEED', d: del }, true)
  })
}

export function removeDictation(key: string) {
  updateEvaluation((draft) => {
    const { date } = draft.dictation.dates.find((d) => d.key === key)!
    draft.dictation.dates = draft.dictation.dates.filter((d) => d.key !== key)
    for (const values of Object.values(draft.dictation.errors)) delete values[key]
    record(draft, { sid: 0, kind: 'CALENDAR', date, item: 'DICTATION', d: del }, true)
  })
}

/** Las lecturas siguientes se recorren un número. */
export function removeReading(trimester: number, reading: number) {
  updateEvaluation((draft) => {
    const total = draft.comprehension.readings[trimester]
    draft.comprehension.readings[trimester] = total - 1
    for (const scores of Object.values(draft.comprehension.scores)) scores[trimester].splice(reading, 1)
    const titles = (draft.comprehension.titles ??= {})
    for (let n = reading + 1; n <= total; n++) {
      const next = titles[`${trimester + 1}-${n + 1}`]
      if (next) titles[`${trimester + 1}-${n}`] = next
      else delete titles[`${trimester + 1}-${n}`]
    }
    record(draft, { sid: 0, kind: 'CALENDAR', date: null, item: `READING-T${trimester + 1}-${reading + 1}`, d: del }, true)
  })
}

// Rubros y campos formativos. Se cambian por trimestre y valen para todo el grupo (`sid` 0).
function editRubric(trimester: number, item: string, d: Record<string, unknown>, change: (grades: TrimesterGrades) => void) {
  updateEvaluation((draft) => {
    change(draft.grades[trimester])
    record(draft, { sid: 0, kind: 'RUBRIC', date: null, item: `T${trimester + 1}-${item}`, d }, true)
  })
}
const fieldOf = (grades: TrimesterGrades, key: string) => grades.fields.find((f) => f.key === key)!

export function setWeight(trimester: number, field: string, index: number, to: Grade[], weight: number) {
  editRubric(trimester, field, { rubro: index, grados: to, porcentaje: weight }, (grades) => {
    for (const grade of to) fieldOf(grades, field).parts[index].weight[grade] = weight
  })
}

/** Máximo de una columna: puntos de una captura (`col`) o palabras por minuto de velocidad (`col` null). */
export function setMax(trimester: number, field: string, index: number, col: string | null, to: Grade[], max: number) {
  editRubric(trimester, field, { rubro: index, col, grados: to, maximo: max }, (grades) => {
    const part = fieldOf(grades, field).parts[index]
    const source = part.source.type === 'input' ? part.source : part.source.type === 'average' ? part.source.parts.find((p) => p.col === col) : undefined
    for (const grade of to) {
      if (source?.scale) source.scale[grade] = max
      else if (source?.max) source.max[grade] = max
      else part.max[grade] = max
    }
  })
}

/** `index` null agrega el rubro al final del campo. */
export function saveRubric(trimester: number, field: string, index: number | null, part: GradePart) {
  editRubric(trimester, field, { rubro: index, parte: part }, (grades) => {
    const parts = fieldOf(grades, field).parts
    if (index === null) parts.push(part)
    else parts[index] = part
  })
}

const columnsOf = (part: GradePart) => (part.source.type === 'input' ? [part.source.col] : part.source.type === 'average' ? part.source.parts.map((p) => p.col) : [])

/** Borra las capturas de columnas que ya ningún rubro usa. */
function dropColumns(grades: TrimesterGrades, columns: string[]) {
  const used = new Set(grades.fields.flatMap((f) => f.parts.flatMap(columnsOf)))
  for (const values of Object.values(grades.inputs)) for (const col of columns) if (!used.has(col)) delete values[col]
}

export function removeRubric(trimester: number, field: string, index: number) {
  editRubric(trimester, field, { rubro: index, del: true }, (grades) => {
    const [removed] = fieldOf(grades, field).parts.splice(index, 1)
    dropColumns(grades, columnsOf(removed))
  })
}

/** `key` null crea un campo formativo nuevo, sin rubros. */
export function saveField(trimester: number, key: string | null, title: string) {
  const id = key ?? `c-${Date.now().toString(36)}`
  editRubric(trimester, id, { titulo: title }, (grades) => {
    if (key === null) grades.fields.push({ key: id, title, parts: [] })
    else fieldOf(grades, key).title = title
  })
  return id
}

export function removeField(trimester: number, key: string) {
  editRubric(trimester, key, { del: true }, (grades) => {
    const columns = fieldOf(grades, key).parts.flatMap(columnsOf)
    grades.fields = grades.fields.filter((f) => f.key !== key)
    for (const values of Object.values(grades.extra)) delete values[key]
    dropColumns(grades, columns)
  })
}

// Aprendizajes: cada grado tiene su lista dentro de cada campo y trimestre.
function editItems(trimester: number, group: string, d: Record<string, unknown>, change: (target: LearningGroup, draft: EvaluationData) => void) {
  updateEvaluation((draft) => {
    change(draft.learning[trimester].find((g) => g.key === group)!, draft)
    record(draft, { sid: 0, kind: 'RUBRIC', date: null, item: `T${trimester + 1}-${group}-aprendizaje`, d }, true)
  })
}

/** `key` null agrega un aprendizaje nuevo en los grados indicados. */
export function saveItem(trimester: number, group: string, to: Grade[], key: string | null, label: string) {
  const id = key ?? `n-${Date.now().toString(36)}`
  editItems(trimester, group, { grados: to, aprendizaje: id, titulo: label }, (target) => {
    for (const grade of to) {
      const item = target.items[grade].find((i) => i.key === id)
      if (item) item.label = label
      else target.items[grade].push({ key: id, label })
    }
  })
}

export function removeItem(trimester: number, group: string, grade: Grade, key: string) {
  editItems(trimester, group, { grados: [grade], aprendizaje: key, del: true }, (target, draft) => {
    target.items[grade] = target.items[grade].filter((i) => i.key !== key)
    for (const student of draft.students) if (String(student.grade) === grade) delete target.values[student.id]?.[key]
  })
}

/** Crea (id 0) o reemplaza una asignatura. El id nunca se reutiliza, igual que en la terminal. */
export function saveSubject(subject: Subject) {
  updateEvaluation((draft) => {
    const catalog = (draft.catalog ??= emptyCatalog())
    const index = catalog.subjects.findIndex((s) => s.id === subject.id)
    const saved = index < 0 ? { ...subject, id: catalog.next++ } : subject
    if (index < 0) catalog.subjects.push(saved)
    else catalog.subjects[index] = saved
    record(draft, { sid: 0, kind: 'SUBJECT', date: null, item: `A-${saved.id}`, d: { ...saved } }, index >= 0)
  })
}

export function removeSubject(id: number) {
  updateEvaluation((draft) => {
    if (!draft.catalog) return
    draft.catalog.subjects = draft.catalog.subjects.filter((s) => s.id !== id)
    record(draft, { sid: 0, kind: 'SUBJECT', date: null, item: `A-${id}`, d: del }, true)
  })
}

/** Sustituye la lista por la leída de la tarjeta. No se anota como cambio: nadie corrigió nada. */
export function importCatalog(catalog: Catalog) {
  updateEvaluation((draft) => {
    // El siguiente id nunca baja, para no repetir el de una asignatura borrada.
    draft.catalog = { ...catalog, next: Math.max(catalog.next, draft.catalog?.next ?? 1) }
  })
}
