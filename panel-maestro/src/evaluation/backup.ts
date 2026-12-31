/** Lee una copia hecha con «Descargar copia». Módulo puro: si algo no cuadra, lanza y no se toca nada. */
import type { EvaluationData } from './types'

type Obj = Record<string, unknown>
const object = (v: unknown): v is Obj => typeof v === 'object' && v !== null && !Array.isArray(v)
const list = (v: unknown): v is unknown[] => Array.isArray(v)
/** Columnas y lo capturado en ellas, por alumno. */
const table = (v: unknown, columns: string) => object(v) && list(v[columns]) && object(v.values)

export function parseBackup(text: string): EvaluationData {
  let data: unknown
  try { data = JSON.parse(text) }
  catch { throw new Error('El archivo está dañado o no es una copia.') }
  const complete = object(data) && data.version === 1 && typeof data.cycle === 'string' && /^\d{4}-\d{4}$/.test(data.cycle)
    && list(data.events)
    && list(data.students) && data.students.length > 0
    && data.students.every((s) => object(s) && Number.isInteger(s.id) && Number.isInteger(s.grade) && typeof s.name === 'string')
    && object(data.comprehension) && list(data.comprehension.readings) && object(data.comprehension.scores)
    && table(data.speed, 'dates') && object((data.speed as Obj).levels)
    && object(data.dictation) && list(data.dictation.dates) && object(data.dictation.errors) && object(data.dictation.levels)
    && object(data.math) && table(data.math.progress, 'columns') && table(data.math.operations, 'columns') && object(data.math.tables) && object(data.math.tables.values)
    && list(data.learning) && data.learning.length === 3 && data.learning.every(list)
    && list(data.grades) && data.grades.length === 3
    && data.grades.every((g) => object(g) && list(g.fields) && object(g.inputs) && object(g.extra) && list(g.enrolled))
  if (!complete) throw new Error('Ese archivo no es una copia completa de Evaluación.')
  return data as unknown as EvaluationData
}
