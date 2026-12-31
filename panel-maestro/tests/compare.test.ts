import { beforeEach, describe, expect, it, vi } from 'vitest'
import { compare, differences, parseCard, updateCard, defaultChoice } from '../src/evaluation/compare'
import type { EvaluationData } from '../src/evaluation/types'
import { crc32, zip } from '../src/evaluation/zip'

/** Datos inventados: ningún alumno real. */
const data = (): EvaluationData => ({
  version: 1, cycle: '2026-2027', events: [],
  students: [{ id: 1, grade: 3, name: 'Álumno Prueba  Uno' }],
  comprehension: { readings: [1, 0, 0], scores: { '1': [[[3, 2, 1]], [], []] } },
  speed: { dates: [{ key: 'A', trimester: 1, month: 'septiembre', label: '1 sep', x: 1, date: '2026-09-01' }, { key: 'B', trimester: 1, month: 'octubre', label: '1 oct', x: 2, date: '2026-10-01' }], values: { '1': { A: 60, B: 70 } }, levels: { '3': [60, 84, 99], '4': [85, 99, 114] } },
  dictation: { dates: [{ key: 'A', trimester: 1, label: 'D-0109', words: 20, date: '2026-09-01' }], errors: { '1': { A: 2 } }, levels: { '3': [0.3, 0.2], '4': [0.2, 0.1] } },
  math: { progress: { columns: [], values: {} }, operations: { columns: [], values: {} }, tables: { values: {} } },
  learning: [[], [], []],
  grades: [0, 1, 2].map(() => ({ fields: [], inputs: {}, extra: {}, enrolled: [] })),
})

/** La tarjeta usa otro número para el mismo alumno y tiene además uno de prueba. */
const files = () => ({
  'banco_escolar/manifiesto.json': JSON.stringify({ version: 1, ciclo: '2026-2027', alumnos: 2, velocidad: { mediciones: [{ fecha: '2026-10-01', trimestre: 1 }, { fecha: '2026-11-01', trimestre: 1 }], niveles_ppm_por_grado: {} }, dictados: [] }),
  'banco_escolar/respaldo/manifiesto.json': '{}',
  'banco_escolar/alumnos.json': JSON.stringify([{ id: 5, grado: 3, nombre: 'Alumno Prueba Uno' }, { id: 9, grado: 3, nombre: 'Test' }]),
  'banco_escolar/alumnos/05.json': JSON.stringify({ id: 5, ppm: [75, 80], errores: [], comprension: [], otro: 'se conserva' }),
  'banco_escolar/alumnos/09.json': JSON.stringify({ id: 9, ppm: [10, 11], errores: [], comprension: [] }),
})

describe('Comparar con la tarjeta', () => {
  it('lista solo lo distinto, por nombre, y propone copiar lo que está en un lado', () => {
    const list = differences(data(), parseCard(files()))
    expect(list.map((d) => [d.kind, d.date, d.panel, d.card, d.type, defaultChoice(d)])).toEqual([
      ['dictation', '2026-09-01', 2, null, 'panel', 'panel'],
      ['reading', '', [3, 2, 1], null, 'panel', 'panel'],
      ['speed', '2026-09-01', 60, null, 'panel', 'panel'],
      ['speed', '2026-10-01', 70, 75, 'conflict', 'skip'],
      ['speed', '2026-11-01', null, 80, 'card', 'card'],
    ])
  })

  it('escribe la tarjeta alineada con su manifiesto sin perder datos ajenos', () => {
    const card = parseCard(files())
    const chosen = differences(data(), card).filter((d) => defaultChoice(d) === 'panel')
    const { files: out, skipped } = updateCard(card, chosen, data())
    expect(skipped).toEqual([])
    const manifest = out['manifiesto.json'] as ReturnType<typeof parseCard>['manifest']
    expect(manifest.velocidad.mediciones.map((m) => m.fecha)).toEqual(['2026-09-01', '2026-10-01', '2026-11-01'])
    expect(manifest.dictados).toEqual([{ etiqueta: 'D-0109', fecha: '2026-09-01', palabras: 20, trimestre: 1 }])
    expect(out['alumnos/05.json']).toEqual({ id: 5, ppm: [60, 75, 80], errores: [2], comprension: [{ trimestre: 1, lectura: 1, lic: [3, 2, 1] }], otro: 'se conserva', calificacion_dictado_t1: 9 })
    expect(out['alumnos/09.json']).toEqual({ id: 9, ppm: [null, 10, 11], errores: [null], comprension: [] })
    expect(parseCard(files()).students[0].file.ppm).toEqual([75, 80])
  })

  it('rechaza una carpeta incompleta', () => {
    expect(() => parseCard({ 'x/alumnos.json': '[]' })).toThrow(/manifiesto/)
    const missing: Record<string, string> = files()
    delete missing['banco_escolar/alumnos/05.json']
    expect(() => parseCard(missing)).toThrow(/05/)
  })
})

describe('Copiar de la tarjeta al Panel', () => {
  beforeEach(() => { vi.resetModules(); localStorage.clear(); localStorage.setItem('panel-evaluation-v1', JSON.stringify(data())) })

  it('agrega las fechas que faltan y deja ambos lados iguales', async () => {
    const card = parseCard(files())
    const { applyFromCard } = await import('../src/evaluation/edits')
    const { getEvaluation } = await import('../src/evaluation/store')
    const chosen = differences(data(), card).filter((d) => d.card !== null)
    applyFromCard(chosen, card)
    const after = getEvaluation()!
    expect(after.speed.dates.map((d) => d.date)).toEqual(['2026-09-01', '2026-10-01', '2026-11-01'])
    expect(differences(after, card).filter((d) => d.card !== null)).toEqual([])
  })
})

describe('Calificación de dictado', () => {
  /** La tarjeta ya calificó sobre 40 palabras, aunque solo lista 20. */
  const card = () => parseCard({
    'x/manifiesto.json': JSON.stringify({ version: 1, velocidad: { mediciones: [] }, dictados: [{ etiqueta: 'D-0109', fecha: '2026-09-01', palabras: 20, trimestre: 1 }] }),
    'x/alumnos.json': JSON.stringify([{ id: 5, grado: 3, nombre: 'Alumno Prueba Uno' }, { id: 9, grado: 3, nombre: 'Test' }]),
    'x/alumnos/05.json': JSON.stringify({ id: 5, ppm: [], errores: [4], comprension: [], calificacion_dictado_t1: 9 }),
    'x/alumnos/09.json': JSON.stringify({ id: 9, ppm: [], errores: [null], comprension: [], calificacion_dictado_t1: 10 }),
  })
  const grades = (files: Record<string, unknown>) => ['05', '09'].map((n) => (files[`alumnos/${n}.json`] as { calificacion_dictado_t1: number | null } | undefined)?.calificacion_dictado_t1)

  it('al cambiar las palabras recalcula a todos sobre el total de la terminal', () => {
    const mine = data()
    mine.speed = { dates: [], values: {}, levels: mine.speed.levels }
    mine.dictation.dates[0].words = 30
    mine.dictation.errors = { '1': { A: 5 } }
    const chosen = differences(mine, card())
    const out = updateCard(card(), chosen.filter((d) => d.kind === 'words' || d.kind === 'dictation'), mine).files
    // 40 + 10 palabras; el alumno 9 no tiene errores y conserva el 10.
    expect(grades(out)).toEqual([9, undefined])
    expect((out['alumnos/05.json'] as { errores: number[] }).errores).toEqual([5])
  })

  it('al borrar lo capturado deja al alumno sin calificación', () => {
    const mine = data()
    mine.dictation.errors = {}
    const found = differences(mine, card(), new Set(['dictation|1|1|2026-09-01|1'])).filter((d) => d.kind === 'dictation')
    expect(grades(updateCard(card(), found, mine).files)[0]).toBeNull()
  })
})

describe('Borrados', () => {
  const at = (list: ReturnType<typeof differences>, key: string) => list.find((d) => d.key === key)!
  const speed = 'speed|1|1|2026-10-01|1'

  it('lo borrado en el Panel no regresa solo y se puede borrar en la terminal', () => {
    const mine = data()
    delete mine.speed.values['1'].B
    mine.events.push({ v: 1, op: 'x', dev: 'x', sid: 1, kind: 'READING', date: '2026-10-01', item: null, d: { del: true }, at: 0, origin: 'PANEL', ver: 2, base: 1 })
    const card = parseCard(files())
    const found = at(differences(mine, card), speed)
    expect([found.deleted, defaultChoice(found)]).toEqual(['panel', 'skip'])
    const out = updateCard(card, [found], mine).files
    expect((out['alumnos/05.json'] as { ppm: unknown[] }).ppm).toEqual([null, 80])
  })

  it('una lectura quitada en el Panel tampoco regresa y se borra de la tarjeta', () => {
    const contents: Record<string, string> = files()
    contents['banco_escolar/alumnos/05.json'] = JSON.stringify({ id: 5, ppm: [75, 80], errores: [], comprension: [{ trimestre: 2, lectura: 6, lic: [3, 3, 3] }] })
    const mine = data()
    mine.events.push({ v: 1, op: 'x', dev: 'x', sid: 0, kind: 'CALENDAR', date: null, item: 'READING-T2-6', d: { del: true }, at: 0, origin: 'PANEL', ver: 2, base: 1 })
    const card = parseCard(contents)
    const found = at(differences(mine, card), 'reading|1|2||6')
    expect(found.deleted).toBe('panel')
    expect((updateCard(card, [found], mine).files['alumnos/05.json'] as { comprension: unknown[] }).comprension).toEqual([])
  })

  it('lo borrado en la terminal no se reescribe solo', () => {
    const card = parseCard(files())
    const found = at(differences(data(), card, new Set(['speed|1|1|2026-09-01|1'])), 'speed|1|1|2026-09-01|1')
    expect([found.deleted, defaultChoice(found)]).toEqual(['card', 'skip'])
  })

  it('anota lo que coincide', () => {
    const mine = data()
    mine.speed.values['1'].B = 75
    expect(compare(mine, parseCard(files())).same).toContain(speed)
  })
})

describe('Dos pestañas', () => {
  beforeEach(() => { vi.resetModules(); localStorage.clear(); localStorage.setItem('panel-evaluation-v1', JSON.stringify(data())) })

  it('guardar no borra lo que guardó la otra', async () => {
    const { setSpeed } = await import('../src/evaluation/edits')
    const other = data()
    other.speed.values['1'].B = 99
    localStorage.setItem('panel-evaluation-v1', JSON.stringify(other))
    setSpeed('1', 'A', 65)
    expect(JSON.parse(localStorage.getItem('panel-evaluation-v1')!).speed.values['1']).toEqual({ A: 65, B: 99 })
  })
})

describe('zip', () => {
  it('lleva CRC y el índice de archivos', async () => {
    expect(crc32(new TextEncoder().encode('123456789'))).toBe(0xcbf43926)
    const blob = zip({ 'a/b.json': new TextEncoder().encode('{}') })
    const bytes = new Uint8Array(await new Promise<ArrayBuffer>((resolve) => { const reader = new FileReader(); reader.onload = () => resolve(reader.result as ArrayBuffer); reader.readAsArrayBuffer(blob) }))
    expect([...bytes.slice(0, 4)]).toEqual([0x50, 0x4b, 3, 4])
    expect([...bytes.slice(-22, -18)]).toEqual([0x50, 0x4b, 5, 6])
  })
})

describe('Wi-Fi', () => {
  it('solo acepta una dirección de equipo', async () => {
    const { baseUrl } = await import('../src/evaluation/wifi')
    expect(baseUrl(' http://192.168.1.50/ ')).toBe('http://192.168.1.50')
    expect(() => baseUrl('192.168.1.50/otra?x=1')).toThrow(/dirección/)
  })

  it('trae los datos y envía los cambios con el código y la huella', async () => {
    const { fetchTerminal, sendFiles } = await import('../src/evaluation/wifi')
    const contents = Object.fromEntries(Object.entries(files()).filter(([n]) => !n.includes('respaldo')).map(([n, text]) => [n.replace('banco_escolar/', ''), JSON.parse(text)]))
    const calls: [string, RequestInit][] = []
    vi.stubGlobal('fetch', async (url: string, init: RequestInit) => { calls.push([url, init]); return new Response(JSON.stringify({ rev: 'abc', files: contents, photos: [5] })) })
    const { card, photoIds, connection } = await fetchTerminal('10.0.0.2', '123 456')
    expect([card.students.map((s) => s.id), photoIds, connection.rev]).toEqual([[5, 9], [5], 'abc'])
    await sendFiles(connection, { 'alumnos/05.json': {} })
    expect(calls[1][0]).toBe('http://10.0.0.2/api/sync/apply?code=123456&rev=abc')
    expect(calls[1][1].method).toBe('POST')
    vi.unstubAllGlobals()
  })
})
