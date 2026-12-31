import { describe, expect, it } from 'vitest'
import { parseBackup } from '../src/evaluation/backup'

/** Datos inventados: ningún alumno real. */
const copy = () => ({
  version: 1, cycle: '2026-2027', events: [], students: [{ id: 1, grade: 3, name: 'Alumno Prueba' }],
  comprehension: { readings: [1, 0, 0], scores: {} },
  speed: { dates: [], values: {}, levels: {} },
  dictation: { dates: [], errors: {}, levels: {} },
  math: { progress: { columns: [], values: {} }, operations: { columns: [], values: {} }, tables: { values: {} } },
  learning: [[], [], []],
  grades: [0, 1, 2].map(() => ({ fields: [], inputs: {}, extra: {}, enrolled: [] })),
})

describe('Restaurar copia', () => {
  it('acepta una copia completa', () => {
    expect(parseBackup(JSON.stringify(copy())).students).toHaveLength(1)
  })

  it.each([
    ['no es JSON', '{'],
    ['es otro JSON', '{"archivos":{}}'],
    ['no trae alumnos', JSON.stringify({ ...copy(), students: [] })],
    ['le faltan calificaciones', JSON.stringify({ ...copy(), grades: [] })],
    ['le falta matemáticas', JSON.stringify({ ...copy(), math: undefined })],
  ])('rechaza un archivo que %s', (_, text) => {
    expect(() => parseBackup(text)).toThrow()
  })
})
