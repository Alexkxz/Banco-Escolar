/** Cálculos equivalentes a las fórmulas del Excel. Módulo puro: `null` significa "sin dato", nunca cero. */
import type { EvaluationData, Grade, Source, Values } from './types'

const present = (values: (number | null | undefined)[]) => values.filter((v): v is number => typeof v === 'number')
export const average = (values: (number | null | undefined)[]) => {
  const list = present(values)
  return list.length ? list.reduce((a, b) => a + b, 0) / list.length : null
}
export const round1 = (value: number) => Math.round((value + Number.EPSILON) * 10) / 10
export const gradeOf = (data: EvaluationData, id: string): Grade => (data.students.find((s) => String(s.id) === id)?.grade === 4 ? '4' : '3')

/** Promedios 0-10 de literal, inferencial y crítica, más el general. */
export function comprehensionSummary(data: EvaluationData, id: string, trimester: number) {
  const readings = data.comprehension.scores[id]?.[trimester] ?? []
  const aspects = [0, 1, 2].map((i) => {
    const value = average(readings.map((r) => r[i]))
    return value === null ? null : (value / 3) * 10
  })
  return { literal: aspects[0], inferential: aspects[1], critical: aspects[2], average: average(aspects) }
}

/** Palabras por minuto proyectadas (PRONOSTICO.LINEAL del Excel) al cierre del trimestre. */
export function speedForecast(data: EvaluationData, id: string, mode: 'T1' | 'T2' | 'T3') {
  const values = data.speed.values[id] ?? {}
  const columns = data.speed.dates.filter((d) => d.trimester <= Number(mode[1]))
  const points = columns.flatMap((d) => (typeof values[d.key] === 'number' ? [[d.x, values[d.key] as number]] : []))
  if (points.length < 2) return mode === 'T3' ? speedLast(data, id) : null
  const meanX = average(points.map((p) => p[0]))!
  const meanY = average(points.map((p) => p[1]))!
  const spread = points.reduce((sum, [x]) => sum + (x - meanX) ** 2, 0)
  if (!spread) return meanY
  const slope = points.reduce((sum, [x, y]) => sum + (x - meanX) * (y - meanY), 0) / spread
  // El Excel usa CONTARA(C:M), que incluye la columna del nombre: x = cantidad de datos + 1.
  const forecast = meanY + slope * (points.length + 1 - meanX)
  if (mode !== 'T3') return forecast
  return Math.max(forecast, speedLast(data, id) ?? forecast)
}

export function speedLast(data: EvaluationData, id: string) {
  const values = data.speed.values[id] ?? {}
  return present(data.speed.dates.map((d) => values[d.key])).at(-1) ?? null
}

export type Level = 'RA' | 'CE' | 'E' | 'AV'
export const levelLabels: Record<Level, string> = { RA: 'Requiere apoyo', CE: 'Cerca del estándar', E: 'Estándar', AV: 'Avanzado' }

export function speedLevel(data: EvaluationData, id: string, ppm: number | null): Level | null {
  if (ppm === null) return null
  const [ra, ce, e] = data.speed.levels[gradeOf(data, id)]
  return ppm < ra ? 'RA' : ppm <= ce ? 'CE' : ppm <= e ? 'E' : 'AV'
}

/** Calificación 0-10 del trimestre: un dictado sin capturar cuenta como 0 errores, como en el Excel. */
export function dictationGrade(data: EvaluationData, id: string, trimester: number) {
  const values = data.dictation.errors[id] ?? {}
  // Sin dictados propios en el trimestre se usa el anterior, como en el Excel.
  let dates: EvaluationData['dictation']['dates'] = []
  for (let t = trimester + 1; t > 0 && !dates.length; t--) {
    const list = data.dictation.dates.filter((d) => d.trimester === t)
    if (present(list.map((d) => values[d.key])).length) dates = list
  }
  if (!dates.length) return null
  // Un dictado creado en el Panel (llave `n-`) no cuenta hasta que alguien tenga captura.
  // Los del Excel cuentan aunque estén vacíos, como en sus fórmulas.
  dates = dates.filter((d) => !d.key.startsWith('n-') || Object.values(data.dictation.errors).some((list) => typeof list[d.key] === 'number'))
  const words = dates.reduce((sum, d) => sum + d.words, 0)
  const errors = dates.reduce((sum, d) => sum + (values[d.key] ?? 0), 0)
  return ((words - errors) / words) * 10
}

/** Fracción de errores de un dictado y su nivel. */
export function dictationResult(data: EvaluationData, id: string, key: string) {
  const errors = data.dictation.errors[id]?.[key]
  const date = data.dictation.dates.find((d) => d.key === key)
  if (typeof errors !== 'number' || !date) return null
  const ratio = errors / date.words
  const [ra, ce] = data.dictation.levels[gradeOf(data, id)]
  return { ratio, level: (ratio >= ra ? 'RA' : ratio > ce ? 'CE' : 'E') as Level }
}

export const progressSummary = (data: EvaluationData, id: string) => {
  const values = data.math.progress.values[id] ?? {}
  const list = present(data.math.progress.columns.map((c) => values[c.key]))
  return list.length ? { final: list.at(-1)!, percent: list.at(-1)! / 10, advance: list.at(-1)! - list[0] } : null
}
export const tablesAverage = (data: EvaluationData, id: string) => {
  const values = data.math.tables.values[id] ?? {}
  // El Excel promedia las tablas 1 a 10; la 11 y la 12 no cuentan.
  const value = average(Array.from({ length: 10 }, (_, i) => values[String(i + 1)]))
  return value === null ? null : (value * 10) / 3
}

export function learningAverage(data: EvaluationData, trimester: number, key: string, id: string) {
  // 'a+b' promedia los dos grupos, como la columna AM del 2.º trimestre.
  return average(key.split('+').map((name) => {
    const group = data.learning[trimester]?.find((g) => g.key === name)
    const value = group ? average(group.items[gradeOf(data, id)].map((i) => group.values[id]?.[i.key])) : null
    return value === null ? null : (value * 10) / 3
  }))
}

function scaled(data: EvaluationData, trimester: number, id: string, source: Source, max: number | null): number | null {
  const grade = gradeOf(data, id)
  const inputs: Values = data.grades[trimester].inputs[id] ?? {}
  const curve = (value: number | null, scale: number | 'M', peers: () => (number | null)[]) => {
    if (value === null) return null
    if (scale !== 'M') return (value * 10) / scale
    const best = Math.max(0, ...present(peers()))
    if (!best) return null
    const raw = (value * 10) / best
    return raw > Math.round(raw) ? raw : Math.round(raw)
  }
  const classmates = data.students.filter((s) => gradeOf(data, String(s.id)) === grade).map((s) => String(s.id))
  switch (source.type) {
    case 'dictation': { const value = dictationGrade(data, id, trimester); return value === null || !max ? null : (value * 10) / max }
    case 'comprehension': return comprehensionSummary(data, id, trimester).average
    case 'speed': { const ppm = speedForecast(data, id, source.mode); return ppm === null || !max ? null : Math.min(10, (ppm * 10) / max) }
    case 'literacy3': {
      const group = data.learning[trimester]?.find((g) => g.key === 'lenguaje')
      const value = group ? average(group.items[grade].slice(0, 3).map((i) => group.values[id]?.[i.key])) : null
      return value === null ? null : (value * 10) / 3
    }
    case 'learning': {
      const value = learningAverage(data, trimester, source.group, id)
      return source.scale ? curve(value, source.scale[grade], () => classmates.map((o) => learningAverage(data, trimester, source.group, o))) : value
    }
    case 'input': {
      // Una captura vacía cuenta como 0, igual que una celda vacía en el Excel.
      const value = inputs[source.col] ?? 0
      if (source.scale) return curve(value, source.scale[grade], () => classmates.map((o) => data.grades[trimester].inputs[o]?.[source.col] ?? null))
      const top = source.max?.[grade] ?? max
      if (!top) return value
      return source.cap ? Math.min(10, (value * 10) / top) : (value * 10) / top
    }
    case 'average': {
      const list = source.parts.map((part) => scaled(data, trimester, id, part, null))
      return list.some((v) => v === null) ? null : average(list)
    }
  }
}

/** ¿El alumno tiene algo capturado de este rubro en el propio trimestre? */
function hasData(data: EvaluationData, trimester: number, id: string, source: Source): boolean {
  const any = (values: Values | undefined, keys: string[]) => keys.some((key) => typeof values?.[key] === 'number')
  const own = (dates: { key: string; trimester: number }[]) => dates.filter((d) => d.trimester === trimester + 1).map((d) => d.key)
  const learned = (groups: string[], first?: number) => groups.some((name) => {
    const group = data.learning[trimester]?.find((g) => g.key === name)
    return !!group && any(group.values[id], group.items[gradeOf(data, id)].slice(0, first).map((i) => i.key))
  })
  switch (source.type) {
    case 'dictation': return any(data.dictation.errors[id], own(data.dictation.dates))
    case 'speed': return any(data.speed.values[id], own(data.speed.dates))
    case 'comprehension': return comprehensionSummary(data, id, trimester).average !== null
    case 'learning': return learned(source.group.split('+'))
    case 'literacy3': return learned(['lenguaje'], 3)
    case 'input': return typeof data.grades[trimester].inputs[id]?.[source.col] === 'number'
    case 'average': return source.parts.some((part) => hasData(data, trimester, id, part))
  }
}

export interface FieldResult { key: string; title: string; parts: { label: string; score: number | null; weight: number }[]; extra: number; grade: number | null; missing: string[] }

export function fieldResults(data: EvaluationData, trimester: number, id: string): FieldResult[] {
  const grade = gradeOf(data, id)
  // Quien ya tiene captura manual cuenta sus vacíos como el Excel; los demás solo muestran lo que sí tiene datos.
  const enrolled = data.grades[trimester].enrolled.includes(id)
  return data.grades[trimester].fields.map((field) => {
    const parts = field.parts.map((part) => ({ label: part.label, weight: part.weight[grade], score: enrolled || hasData(data, trimester, id, part.source) ? scaled(data, trimester, id, part.source, part.max[grade]) : null }))
    const extra = data.grades[trimester].extra[id]?.[field.key] ?? 0
    const missing = parts.filter((p) => p.score === null && p.weight > 0).map((p) => p.label)
    const points = parts.reduce((sum, p) => sum + ((p.score ?? 0) * p.weight) / 10, 0)
    // Una sola evaluación sin peso adicional (De lo humano, 1.er trimestre) se toma directa.
    return { key: field.key, title: field.title, parts, extra, missing, grade: missing.length || !parts.some((p) => p.weight > 0) ? null : round1((points + extra) / 10) }
  })
}

export function trimesterAverage(data: EvaluationData, trimester: number, id: string) {
  const results = fieldResults(data, trimester, id)
  // Sin captura manual solo hay promedio cuando todos los campos con rubros ya tienen calificación.
  if (!data.grades[trimester].enrolled.includes(id) && results.some((f) => f.grade === null && f.parts.some((p) => p.weight > 0))) return null
  return average(results.map((f) => f.grade))
}
