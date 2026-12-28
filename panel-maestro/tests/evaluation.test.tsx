import { cleanup, render, screen, within } from '@testing-library/react'
import userEvent from '@testing-library/user-event'
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest'
import type { EvaluationData } from '../src/evaluation/types'

/** Datos inventados: ningún alumno real. */
const fixture: EvaluationData = {
  version: 1,
  cycle: '2026-2027',
  events: [],
  students: [{ id: 1, grade: 3, name: 'Alumno Prueba Uno' }, { id: 2, grade: 4, name: 'Alumno Prueba Dos' }],
  comprehension: { readings: [2, 1, 1], scores: {} },
  speed: { dates: [{ key: 'D', trimester: 1, month: 'Septiembre', label: '1 sep', x: 1, date: '2026-09-01' }], values: {}, levels: { '3': [60, 84, 99], '4': [85, 99, 114] } },
  dictation: { dates: [{ key: 'D', trimester: 1, label: 'D1', words: 20, date: '2026-09-01' }], errors: {}, levels: { '3': [0.3, 0.2], '4': [0.2, 0.1] } },
  math: { progress: { columns: [{ key: 'C', label: 'Septiembre' }], values: {} }, operations: { columns: [{ key: 'C', label: 'Suma' }], values: {} }, tables: { values: {} } },
  learning: [[{ key: 'lenguaje', title: 'Lenguajes', items: { '3': [{ key: 'D', label: 'Aprendizaje ficticio' }], '4': [] }, values: {} }], [], []],
  grades: [0, 1, 2].map(() => ({ fields: [{ key: 'lenguaje', title: 'Lenguajes', parts: [{ label: 'Libreta', source: { type: 'input', col: 'E', label: 'Libreta', cap: false }, weight: { '3': 100, '4': 100 }, max: { '3': 20, '4': 20 } }] }], inputs: {}, extra: {}, enrolled: ['1'] })),
}

async function open() {
  const { EvaluationPage } = await import('../src/evaluation/EvaluationPage')
  render(<EvaluationPage />)
}
const stored = () => JSON.parse(localStorage.getItem('panel-evaluation-v1')!) as EvaluationData

beforeEach(() => { vi.resetModules(); localStorage.clear(); localStorage.setItem('panel-evaluation-v1', JSON.stringify(fixture)) })
afterEach(() => { cleanup(); vi.doUnmock('../src/evaluation/store'); localStorage.clear() })

describe('Página de Evaluación', () => {
  it('filtra por grado, guarda un dato con su registro de cambio y distingue vacío de cero', async () => {
    const user = userEvent.setup()
    await open()
    expect(screen.getByText('Alumno Prueba Uno')).toBeInTheDocument()
    expect(screen.getByText('Alumno Prueba Dos')).toBeInTheDocument()
    await user.click(screen.getByRole('button', { name: '4.º grado' }))
    expect(screen.queryByText('Alumno Prueba Dos')).not.toBeInTheDocument()
    await user.click(screen.getByRole('button', { name: '3.º grado' }))
    expect(screen.getByText('Alumno Prueba Uno')).toBeInTheDocument()
    const cell = screen.getByLabelText('Alumno Prueba Uno, lectura 1, Literal')
    await user.type(cell, '0{Enter}')
    expect(stored().comprehension.scores['1'][0][0]).toEqual([0, null, null])
    await user.clear(cell)
    await user.tab()
    expect(stored().comprehension.scores['1'][0][0]).toEqual([null, null, null])
    expect(stored().events).toHaveLength(2)
  })

  it('muestra «Sin datos» en 0, 0, 0 y permite ver y nombrar una sola lectura', async () => {
    const user = userEvent.setup()
    localStorage.setItem('panel-evaluation-v1', JSON.stringify({ ...fixture, comprehension: { readings: [2, 1, 1], scores: { '1': [[[0, 0, 0], [3, 3, 3]], [[null, null, null]], [[null, null, null]]] } } }))
    await open()
    expect(screen.getByLabelText('Promedio de Alumno Prueba Uno')).toHaveTextContent('5')
    await user.click(screen.getByRole('button', { name: 'Alumno Prueba Uno, lectura 1: sin datos. Corregir' }))
    expect(screen.getByLabelText('Alumno Prueba Uno, lectura 1, Literal')).toHaveValue('0')
    await user.selectOptions(screen.getByLabelText('Ver'), '1')
    expect(screen.queryByLabelText('Alumno Prueba Uno, lectura 1, Literal')).not.toBeInTheDocument()
    await user.click(screen.getByRole('button', { name: 'Editar lectura 2' }))
    await user.type(screen.getByLabelText('Nombre o fecha (opcional)'), 'Cuento{Enter}')
    expect(stored().comprehension.titles).toEqual({ '1-2': 'Cuento' })
    expect(screen.getByRole('button', { name: 'Editar lectura 2' })).toHaveTextContent('Cuento'); expect(screen.getByRole('table')).toBeInTheDocument()
  })

  it('agrega lectura, medición y dictado en el trimestre elegido', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('button', { name: 'Agregar lectura' }))
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().comprehension.readings).toEqual([3, 1, 1])
    await user.click(screen.getByRole('tab', { name: 'Velocidad' }))
    await user.click(screen.getByRole('button', { name: 'Agregar medición de velocidad' }))
    await user.type(screen.getByLabelText('Fecha'), '2026-09-01')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(screen.getByRole('alert')).toHaveTextContent('Ya hay un registro')
    await user.clear(screen.getByLabelText('Fecha'))
    await user.type(screen.getByLabelText('Fecha'), '2026-09-15')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().speed.dates.map((d) => [d.date, d.x])).toEqual([['2026-09-01', 1], ['2026-09-15', 2]])
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, D1, errores'), '5{Enter}')
    await user.click(screen.getByRole('button', { name: 'Agregar dictado' }))
    await user.type(screen.getByLabelText('Fecha'), '2026-09-08')
    await user.type(screen.getByLabelText('Total de palabras'), '30')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(screen.getByLabelText('Alumno Prueba Uno, D-0809, errores')).toHaveValue('')
    // El dictado nuevo, sin capturas, no sube la calificación: (20 - 5) / 20.
    expect(screen.getByText('7.5')).toBeInTheDocument()
  })

  it('corrige y quita un dictado desde su encabezado', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, D1, errores'), '5{Enter}')
    await user.click(screen.getByRole('button', { name: 'Editar dictado D1' }))
    await user.clear(screen.getByLabelText('Total de palabras'))
    await user.type(screen.getByLabelText('Total de palabras'), '4')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(screen.getByRole('alert')).toHaveTextContent('5 errores')
    await user.clear(screen.getByLabelText('Total de palabras'))
    await user.type(screen.getByLabelText('Total de palabras'), '25')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().dictation.dates[0].words).toBe(25)
    await user.click(screen.getByRole('button', { name: 'Editar dictado D1' }))
    await user.click(screen.getByRole('button', { name: 'Quitar' }))
    await user.click(screen.getByRole('button', { name: 'Sí, quitar' }))
    expect(stored().dictation.dates).toHaveLength(0)
    expect(stored().dictation.errors['1']).toEqual({})
  })

  it('rechaza un valor fuera de rango sin guardarlo', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, D1, errores'), '21{Enter}')
    expect(screen.getByRole('alert')).toHaveTextContent('de 0 a 20')
    expect(stored().events).toHaveLength(0)
  })

  it('calcula la calificación en vivo y avisa en trimestres por confirmar', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('button', { name: '4.º grado' }))
    await user.click(screen.getByRole('tab', { name: 'Calificaciones' }))
    const group = () => screen.getByRole('group', { name: 'Campo formativo' })
    await user.click(within(group()).getByRole('button', { name: 'Lenguajes' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, Lenguajes, Libreta'), '15{Enter}')
    await user.click(within(group()).getByRole('button', { name: 'Resumen' }))
    expect(screen.getAllByRole('cell').map((c) => c.textContent)).toEqual(['7.5', '7.5', '7.5', '0', '0'])
    await user.click(screen.getByRole('button', { name: '2.º trimestre' }))
    expect(screen.getByRole('note')).toHaveTextContent('empiezan vacíos')
  })

  it('cambia porcentajes para todo el grupo o un grado y agrega y quita rubros y campos', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Calificaciones' }))
    await user.click(within(screen.getByRole('group', { name: 'Campo formativo' })).getByRole('button', { name: 'Lenguajes' }))
    const weights = () => stored().grades[0].fields[0].parts.map((p) => [p.label, p.weight['3'], p.weight['4']])
    const weight3 = screen.getByLabelText('Porcentaje de Libreta, Lenguajes, 3.º')
    await user.clear(weight3)
    await user.type(weight3, '80{Enter}')
    expect(weights()).toEqual([['Libreta', 80, 80]])
    await user.click(screen.getByRole('button', { name: 'Solo ese grado' }))
    const weight4 = screen.getByLabelText('Porcentaje de Libreta, Lenguajes, 4.º')
    await user.clear(weight4)
    await user.type(weight4, '70{Enter}')
    expect(weights()).toEqual([['Libreta', 80, 70]])

    await user.click(screen.getAllByRole('button', { name: 'Agregar rubro a Lenguajes' })[0])
    await user.type(screen.getByLabelText('Nombre'), 'Proyecto')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(weights()).toEqual([['Libreta', 80, 70], ['Proyecto', 10, 10]])
    await user.type(screen.getByLabelText('Alumno Prueba Uno, Lenguajes, Proyecto'), '10{Enter}')
    await user.click(screen.getAllByRole('button', { name: 'Editar rubro Proyecto de Lenguajes' })[0])
    await user.click(screen.getByRole('button', { name: 'Quitar' }))
    await user.click(screen.getByRole('button', { name: 'Sí, quitar' }))
    expect(weights()).toEqual([['Libreta', 80, 70]])
    expect(stored().grades[0].inputs['1']).toEqual({})

    await user.click(screen.getByRole('button', { name: 'Agregar campo' }))
    await user.type(screen.getByLabelText('Nombre'), 'Inglés')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().grades[0].fields.map((f) => f.title)).toEqual(['Lenguajes', 'Inglés'])
    await user.click(screen.getAllByRole('button', { name: 'Editar campo Inglés' })[0])
    await user.click(screen.getByRole('button', { name: 'Quitar' }))
    await user.click(screen.getByRole('button', { name: 'Sí, quitar' }))
    expect(stored().grades[0].fields).toHaveLength(1)
    expect(stored().events.filter((e) => e.kind === 'RUBRIC').length).toBe(6)
  })

  it('muestra un estado vacío cuando no hay datos', async () => {
    vi.doMock('../src/evaluation/store', () => ({ useEvaluation: () => null, updateEvaluation: () => undefined }))
    await open()
    expect(screen.getByText('Todavía no hay datos de evaluación')).toBeInTheDocument()
  })
})
