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
    expect(screen.getByTitle('Alumno Prueba Uno')).toBeInTheDocument()
    expect(screen.getByTitle('Alumno Prueba Dos')).toBeInTheDocument()
    await user.click(screen.getByRole('button', { name: '4.º grado' }))
    expect(screen.queryByTitle('Alumno Prueba Dos')).not.toBeInTheDocument()
    await user.click(screen.getByRole('button', { name: '3.º grado' }))
    expect(screen.getByTitle('Alumno Prueba Uno')).toBeInTheDocument()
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
    await user.type(screen.getByLabelText('Alumno Prueba Uno, dictado 1, errores'), '5{Enter}')
    await user.click(screen.getByRole('button', { name: 'Agregar dictado' }))
    await user.type(screen.getByLabelText('Fecha'), '2026-09-08')
    await user.type(screen.getByLabelText('Total de palabras'), '30')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(screen.getByLabelText('Alumno Prueba Uno, dictado 2, errores')).toHaveValue('')
    // El dictado nuevo, sin capturas, no sube la calificación: (20 - 5) / 20.
    expect(screen.getByText('7.5')).toBeInTheDocument()
  })

  it('corrige y quita un dictado desde su encabezado', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, dictado 1, errores'), '5{Enter}')
    await user.click(screen.getByRole('button', { name: 'Editar dictado 1' }))
    await user.clear(screen.getByLabelText('Total de palabras'))
    await user.type(screen.getByLabelText('Total de palabras'), '4')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(screen.getByRole('alert')).toHaveTextContent('5 errores')
    await user.clear(screen.getByLabelText('Total de palabras'))
    await user.type(screen.getByLabelText('Total de palabras'), '25')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().dictation.dates[0].words).toBe(25)
    await user.click(screen.getByRole('button', { name: 'Editar dictado 1' }))
    await user.click(screen.getByRole('button', { name: 'Quitar' }))
    await user.click(screen.getByRole('button', { name: 'Sí, quitar' }))
    expect(stored().dictation.dates).toHaveLength(0)
    expect(stored().dictation.errors['1']).toEqual({})
  })

  it('rechaza un valor fuera de rango sin guardarlo', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    await user.type(screen.getByLabelText('Alumno Prueba Uno, dictado 1, errores'), '21{Enter}')
    expect(screen.getByRole('alert')).toHaveTextContent('de 0 a 20')
    expect(stored().events).toHaveLength(0)
  })

  it('calcula la calificación en vivo y no muestra avisos al cambiar de trimestre', async () => {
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
    expect(screen.queryByRole('note')).not.toBeInTheDocument()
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
    // Propone lo que falta para llegar a 100 en cada grado.
    expect(weights()).toEqual([['Libreta', 80, 70], ['Proyecto', 20, 30]])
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

  it('con Enter pasa a la celda de la derecha y con las flechas cambia de alumno', async () => {
    const user = userEvent.setup()
    await open()
    await user.type(screen.getByLabelText('Alumno Prueba Uno, lectura 1, Literal'), '2{Enter}')
    expect(screen.getByLabelText('Alumno Prueba Uno, lectura 1, Inferencial')).toHaveFocus()
    await user.keyboard('{Shift>}{Enter}{/Shift}{ArrowDown}')
    expect(screen.getByLabelText('Alumno Prueba Dos, lectura 1, Literal')).toHaveFocus()
    await user.keyboard('{ArrowUp}')
    expect(screen.getByLabelText('Alumno Prueba Uno, lectura 1, Literal')).toHaveFocus()
    expect(stored().events).toHaveLength(1)
  })

  it('abrevia a nombre de pila y distingue repetidos con la inicial del apellido', async () => {
    const { shortName } = await import('../src/evaluation/names')
    const all = ['PEREZ LOPEZ ANA MARIA', 'DE LA CRUZ SOTO LUIS', 'RUIZ DIAZ LUIS']
    expect(all.map((name) => shortName(name, all))).toEqual(['Ana Maria', 'Luis C.', 'Luis R.'])
  })

  it('marca velocidad sin dato con «-» o «/» y la quita al vaciar', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Velocidad' }))
    const cell = screen.getByLabelText('Alumno Prueba Uno, 1 sep')
    await user.type(cell, '/{Enter}')
    expect(cell).toHaveValue('-')
    expect(stored().speed.values['1']).toEqual({ D: null })
    await user.clear(cell)
    await user.tab()
    expect(stored().speed.values['1']).toEqual({})
  })

  it('agrega, renombra y quita un aprendizaje', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Aprendizajes' }))
    await user.click(screen.getByRole('button', { name: 'Agregar aprendizaje en 3.º' }))
    await user.type(screen.getByLabelText('Aprendizaje'), 'Nuevo{Enter}')
    await user.type(screen.getByLabelText('Alumno Prueba Uno, Nuevo'), '3{Enter}')
    await user.click(screen.getByRole('button', { name: 'Editar aprendizaje Nuevo' }))
    await user.clear(screen.getByLabelText('Aprendizaje'))
    await user.type(screen.getByLabelText('Aprendizaje'), 'Lee en voz alta{Enter}')
    const items = () => stored().learning[0][0].items['3'].map((i) => i.label)
    expect(items()).toEqual(['Aprendizaje ficticio', 'Lee en voz alta'])
    await user.click(screen.getByRole('button', { name: 'Editar aprendizaje Lee en voz alta' }))
    await user.click(screen.getByRole('button', { name: 'Quitar' }))
    await user.click(screen.getByRole('button', { name: 'Sí, quitar' }))
    expect(items()).toEqual(['Aprendizaje ficticio'])
    expect(stored().learning[0][0].values['1']).toEqual({})
  })

  it('ensancha la columna de alumno y va completando el nombre', async () => {
    const user = userEvent.setup()
    localStorage.setItem('panel-evaluation-v1', JSON.stringify({ ...fixture, students: [{ id: 1, grade: 3, name: 'PEREZ LOPEZ ANA MARIA' }] }))
    await open()
    const name = () => screen.getByTitle('PEREZ LOPEZ ANA MARIA')
    const handle = screen.getByRole('separator', { name: 'Ancho de la columna de alumno' })
    expect(name()).toHaveTextContent('Ana Maria Perez Lopez')
    handle.focus()
    await user.keyboard('{ArrowLeft>10/}')
    expect(name()).not.toHaveTextContent('Maria')
    await user.keyboard('{ArrowRight>10/}')
    expect(name()).toHaveTextContent('Ana Maria Perez Lopez')
    expect(localStorage.getItem('panel-evaluation-name-width')).toBe('345')
  })

  it('cambia el tamaño de letra desde la barra superior y lo recuerda', async () => {
    const user = userEvent.setup()
    const { AppLayout } = await import('../src/layouts/AppLayout')
    const { MemoryRouter } = await import('react-router-dom')
    render(<MemoryRouter><AppLayout /></MemoryRouter>)
    await user.click(screen.getByRole('button', { name: 'Tamaño de letra 100 %. Cambiar a 115 %' }))
    expect(document.documentElement.style.getPropertyValue('--text-zoom')).toBe('1.15')
    expect(localStorage.getItem('panel-text-size')).toBe('115')
  })

  it('numera los dictados con su fecha', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('tab', { name: 'Dictados' }))
    expect(screen.getByRole('button', { name: 'Editar dictado 1' }).closest('th')).toHaveTextContent(/Dictado 1.*1 sep.*2026.*20 palabras/)
  })

  it('reabre el último trimestre y conserva el orden de las pestañas', async () => {
    const user = userEvent.setup()
    await open()
    await user.click(screen.getByRole('button', { name: '2.º trimestre' }))
    const names = () => screen.getAllByRole('tab').map((tab) => tab.textContent)
    screen.getByRole('tab', { name: 'Dictados' }).focus()
    await user.keyboard('{Control>}{ArrowLeft}{ArrowLeft}{/Control}')
    expect(names().slice(0, 3)).toEqual(['Dictados', 'Lecturas', 'Velocidad'])
    cleanup()
    await open()
    expect(screen.getByRole('button', { name: '2.º trimestre' })).toHaveAttribute('aria-pressed', 'true')
    expect(names()[0]).toBe('Dictados')
  })

  it('muestra un estado vacío cuando no hay datos', async () => {
    vi.doMock('../src/evaluation/store', () => ({ useEvaluation: () => null, updateEvaluation: () => undefined }))
    await open()
    expect(screen.getByText('Todavía no hay datos de evaluación')).toBeInTheDocument()
  })
})

describe('Calificaciones automáticas', () => {
  const data = () => {
    const copy = structuredClone(fixture)
    copy.grades[0].enrolled = []
    copy.grades[0].fields[0].parts = [{ label: 'Dictados', source: { type: 'dictation' }, weight: { '3': 100, '4': 100 }, max: { '3': 10, '4': 10 } }]
    copy.dictation.errors = { '1': { D: 2 } }
    return copy
  }

  it('aparecen con los datos capturados, sin captura manual', async () => {
    const { fieldResults, trimesterAverage } = await import('../src/evaluation/calc')
    expect(fieldResults(data(), 0, '1')[0].grade).toBe(9)
    expect(trimesterAverage(data(), 0, '1')).toBe(9)
    expect(fieldResults(data(), 0, '2')[0].grade).toBeNull()
    expect(trimesterAverage(data(), 0, '2')).toBeNull()
  })

  it('no dan calificación mientras un rubro manual siga vacío', async () => {
    const { fieldResults, trimesterAverage } = await import('../src/evaluation/calc')
    const copy = data()
    copy.grades[0].fields[0].parts.push({ label: 'Libreta', source: { type: 'input', col: 'E', label: 'Libreta', cap: false }, weight: { '3': 50, '4': 50 }, max: { '3': 20, '4': 20 } })
    const [field] = fieldResults(copy, 0, '1')
    expect(field.parts.map((p) => p.score)).toEqual([9, null])
    expect(field.grade).toBeNull()
    expect(trimesterAverage(copy, 0, '1')).toBeNull()
  })
})

describe('Asignaturas de la terminal', () => {
  const card = {
    'indice.json': JSON.stringify({ v: 1, sig: 3, asig: [2, 9] }),
    'asig_2.json': JSON.stringify({ v: 2, id: 2, nombre: 'Materia Ficticia', color: 1, icono: 'libro', campos: ['Campo Inventado'], trim: [[{ n: 'Rubro A', p: 60, c: 0, k: 'dictado' }], [], []] }),
  }

  it('lee y vuelve a escribir los archivos de la tarjeta', async () => {
    const { catalogFiles, readCatalog } = await import('../src/evaluation/catalog')
    const { catalog, skipped } = readCatalog(card)
    expect(skipped).toEqual([9])
    expect(catalog.next).toBe(10)
    expect(catalogFiles(catalog)['asig_2.json']).toEqual(JSON.parse(card['asig_2.json']))
    // El id ilegible no se pierde y no se vuelve a usar.
    expect(catalogFiles(catalog)['indice.json']).toEqual({ v: 1, sig: 10, asig: [2, 9] })
    expect(() => readCatalog({})).toThrow(/indice/)
  })

  it('lee el formato anterior como primer trimestre', async () => {
    const { readCatalog } = await import('../src/evaluation/catalog')
    const old = { ...card, 'asig_2.json': JSON.stringify({ v: 1, id: 2, nombre: 'Vieja', color: 0, campos: [], rubros: [{ n: 'Rubro B', p: 40, c: 2 }] }) }
    expect(readCatalog(old).catalog.subjects[0].trimesters.map((t) => t.length)).toEqual([1, 0, 0])
  })

  it('crea asignatura y rubro, y solo entonces los incluye para la terminal', async () => {
    const user = userEvent.setup()
    await open()
    const { terminalFiles } = await import('../src/evaluation/terminal')
    expect(Object.keys(terminalFiles(stored()))).not.toContain('banco_escolar/evaluacion/indice.json')
    await user.click(screen.getByRole('tab', { name: 'Asignaturas' }))
    await user.click(screen.getByRole('button', { name: 'Nueva asignatura' }))
    await user.type(screen.getByLabelText('Nombre'), 'Materia Ficticia')
    await user.type(screen.getByLabelText('Nuevo campo formativo'), 'Campo Inventado{Enter}')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    const subject = screen.getByRole('region', { name: 'Materia Ficticia' })
    await user.click(within(subject).getByRole('button', { name: 'Rubro' }))
    await user.selectOptions(screen.getByLabelText('Vinculado a'), 'dictado')
    await user.click(screen.getByRole('button', { name: 'Guardar' }))
    expect(stored().catalog).toMatchObject({ next: 2, subjects: [{ id: 1, fields: ['Campo Inventado'], trimesters: [[{ name: 'Dictado', percent: 100, kind: 'dictado' }], [], []] }] })
    expect(terminalFiles(stored())['banco_escolar/evaluacion/asig_1.json']).toMatchObject({ v: 2, nombre: 'Materia Ficticia' })
  })
})
