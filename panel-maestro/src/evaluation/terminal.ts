/** Archivos con el mismo formato que la terminal lee en `banco_escolar/` y su registro de cambios. */
import { dictationGrade } from './calc'
import { catalogFiles, DIR } from './catalog'
import type { EvaluationData } from './types'

export function terminalFiles(data: EvaluationData): Record<string, unknown> {
  const speedDates = data.speed.dates.filter((d) => data.students.some((s) => typeof data.speed.values[s.id]?.[d.key] === 'number'))
  const dictationDates = data.dictation.dates.filter((d) => data.students.some((s) => typeof data.dictation.errors[s.id]?.[d.key] === 'number'))
  const levels = Object.fromEntries(Object.entries(data.speed.levels).map(([grade, [ra, ce, e]]) => [grade, { cerca_del_estandar_desde: ra, estandar_desde: ce + 1, avanzado_desde: e + 1 }]))
  const files: Record<string, unknown> = {
    'banco_escolar/manifiesto.json': {
      version: 1, ciclo: data.cycle, alumnos: data.students.length,
      velocidad: { mediciones: speedDates.map((d) => ({ fecha: d.date, trimestre: d.trimester })), niveles_ppm_por_grado: levels },
      dictados: dictationDates.map((d) => ({ etiqueta: d.label, fecha: d.date, palabras: d.words, trimestre: d.trimester })),
    },
    'banco_escolar/alumnos.json': data.students.map((s) => ({ id: s.id, grado: s.grade, nombre: s.name })),
  }
  for (const student of data.students) {
    const id = String(student.id)
    const grade = dictationGrade(data, id, 0)
    files[`banco_escolar/alumnos/${id.padStart(2, '0')}.json`] = {
      id: student.id,
      ppm: speedDates.map((d) => data.speed.values[id]?.[d.key] ?? null),
      errores: dictationDates.map((d) => data.dictation.errors[id]?.[d.key] ?? null),
      calificacion_dictado_t1: grade === null ? null : Math.round(grade * 100) / 100,
      // Una lectura vacía o en 0, 0, 0 no se publica: la terminal la toma como no realizada.
      comprension: (data.comprehension.scores[id] ?? []).flatMap((readings, t) => readings.flatMap((lic, i) => (lic.every((v) => v === null) || lic.every((v) => v === 0) ? [] : [{ trimestre: t + 1, lectura: i + 1, lic }]))),
    }
  }
  // Sin asignaturas no se escribe nada: un índice vacío borraría la lista de la terminal.
  if (data.catalog?.subjects.length) for (const [name, content] of Object.entries(catalogFiles(data.catalog))) files[`${DIR}/${name}`] = content
  return files
}

/** Un archivo `academico/eventos-AAAA-MM.ndjson` por mes, con un cambio por línea. */
export function eventFiles(data: EvaluationData): Record<string, string> {
  const files: Record<string, string> = {}
  for (const event of data.events) {
    const path = `academico/eventos-${new Date(event.at * 1000).toISOString().slice(0, 7)}.ndjson`
    files[path] = (files[path] ?? '') + JSON.stringify(event) + '\n'
  }
  return files
}
