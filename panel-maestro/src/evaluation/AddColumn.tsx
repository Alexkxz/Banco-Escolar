import { useEffect, useState, type FormEvent } from 'react'
import { Plus } from 'lucide-react'
import { Button } from '../components/ui'
import { addDictation, addReading, addSpeedDate, editDictation, editSpeedDate, removeDictation, removeReading, removeSpeedDate, setReadingTitle } from './edits'
import type { EvaluationData } from './types'

const names = { lecturas: 'lectura', velocidad: 'medición de velocidad', dictados: 'dictado' } as const
export type AddKind = keyof typeof names

type Props = { kind: AddKind; data: EvaluationData; trimester: number; save: (action: () => void) => boolean; editing: string | null; onClose: () => void }

/** Alta, corrección y baja de columnas. `editing` es la columna tocada en el encabezado. */
export function AddColumn({ kind, data, trimester, save, editing, onClose }: Props) {
  const [open, setOpen] = useState(false)
  const [date, setDate] = useState('')
  const [words, setWords] = useState('')
  const [title, setTitle] = useState('')
  const [problem, setProblem] = useState('')
  const [done, setDone] = useState('')
  const [removing, setRemoving] = useState(false)
  const [start, end] = [`${data.cycle.slice(0, 4)}-08-01`, `${data.cycle.slice(5)}-07-31`]
  const close = () => { setOpen(false); setDate(''); setWords(''); setTitle(''); setProblem(''); setRemoving(false); onClose() }
  useEffect(() => {
    if (editing === null) return
    const entry = kind === 'velocidad' ? data.speed.dates.find((d) => d.key === editing) : data.dictation.dates.find((d) => d.key === editing)
    setDone(''); setProblem(''); setRemoving(false)
    setDate(entry?.date ?? ''); setWords(entry && 'words' in entry ? String(entry.words) : '')
    setTitle(kind === 'lecturas' ? data.comprehension.titles?.[`${trimester + 1}-${Number(editing) + 1}`] ?? '' : '')
    // Solo al tocar otro encabezado: no se debe pisar lo que se está escribiendo.
  }, [editing])
  const remove = () => {
    const ok = save(() => kind === 'lecturas' ? removeReading(trimester, Number(editing)) : kind === 'velocidad' ? removeSpeedDate(editing!) : removeDictation(editing!))
    if (ok) { close(); setDone('Se quitó.') }
  }
  const submit = (event: FormEvent) => {
    event.preventDefault()
    if (kind !== 'lecturas') {
      if (!date || date < start || date > end) return setProblem('Elige una fecha del ciclo escolar.')
      if ((kind === 'velocidad' ? data.speed.dates : data.dictation.dates).some((d) => d.date === date && d.key !== editing)) return setProblem('Ya hay un registro en esa fecha.')
    }
    const total = Number(words)
    if (kind === 'dictados' && (!Number.isInteger(total) || total < 1 || total > 200)) return setProblem('Las palabras del dictado van de 1 a 200.')
    if (editing !== null) {
      const most = Math.max(0, ...Object.values(data.dictation.errors).map((list) => list[editing] ?? 0))
      if (kind === 'dictados' && total < most) return setProblem(`Un alumno tiene ${most} errores; las palabras no pueden ser menos.`)
      if (save(() => kind === 'lecturas' ? setReadingTitle(trimester, Number(editing), title.trim()) : kind === 'velocidad' ? editSpeedDate(editing, date) : editDictation(editing, date, total))) { close(); setDone('Cambio guardado.') }
      return
    }
    const ok = save(() => kind === 'lecturas' ? addReading(trimester, title.trim()) : kind === 'velocidad' ? addSpeedDate(trimester, date) : addDictation(trimester, date, total))
    if (ok) { close(); setDone(`Se agregó en el ${trimester + 1}.º trimestre, al final o en el orden de su fecha.`) }
  }
  const label = editing === null ? `Agregar ${names[kind]}` : `Editar ${names[kind]}`
  const shown = open || editing !== null
  return <div className="eval-add">
    {done && <span role="status" className="eval-done">{done}</span>}
    <Button variant="primary" onClick={() => { onClose(); setDate(''); setWords(''); setTitle(''); setProblem(''); setDone(''); setOpen(true) }}><Plus size={15} />Agregar {names[kind]}</Button>
    {shown && <div className="eval-overlay" onKeyDown={(event) => { if (event.key === 'Escape') close() }}>
      <form className="eval-dialog card" onSubmit={submit} noValidate role="dialog" aria-modal="true" aria-label={label}>
        <header><h2>{label}</h2><p>{trimester + 1}.º trimestre · se aplica a todos los alumnos</p></header>
        <div className="eval-dialog-fields">
          {kind === 'lecturas' ? <label className="eval-select eval-wide">Nombre o fecha (opcional)<input className="eval-title" autoFocus maxLength={60} placeholder="Ej. El principito · 14 sep" value={title} onChange={(event) => setTitle(event.target.value)} /></label>
            : <label className={`eval-select${kind === 'velocidad' ? ' eval-wide' : ''}`}>Fecha<input className="eval-title" autoFocus type="date" min={start} max={end} value={date} onChange={(event) => setDate(event.target.value)} /></label>}
          {kind === 'dictados' && <label className="eval-select">Total de palabras<input className="eval-title" inputMode="numeric" value={words} onChange={(event) => setWords(event.target.value)} /></label>}
        </div>
        {problem && <p className="eval-error" role="alert">{problem}</p>}
        {removing && <div className="eval-error" role="alert">Se borrará esta columna y lo capturado en ella para todos los alumnos. <Button type="button" onClick={remove}>Sí, quitar</Button></div>}
        <footer>
          {editing !== null && !removing && <Button type="button" className="eval-remove" onClick={() => setRemoving(true)}>Quitar</Button>}
          <Button type="button" onClick={close}>Cancelar</Button>
          <Button variant="primary" type="submit">Guardar</Button>
        </footer>
      </form>
    </div>}
  </div>
}
