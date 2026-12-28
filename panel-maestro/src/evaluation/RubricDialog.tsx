import { useState, type FormEvent } from 'react'
import { Button } from '../components/ui'
import { removeField, removeRubric, saveField, saveRubric } from './edits'
import type { EvaluationData, Grade, GradePart, Source } from './types'

/** `index` null: rubro nuevo; sin `index`: el campo formativo (`field` null es uno nuevo). */
export type RubricTarget = { field: string | null; index?: number | null }

const kinds = { input: 'Captura manual (libreta, proyecto, tarea…)', dictation: 'Dictados (automático)', comprehension: 'Lecturas (automático)', speed: 'Velocidad lectora (automático)', learning: 'Examen de aprendizajes (automático)' }
type Kind = keyof typeof kinds

type Props = { data: EvaluationData; trimester: number; target: RubricTarget; save: (action: () => void) => boolean; onClose: () => void; onSaved: (field: string | null) => void }

export function RubricDialog({ data, trimester, target, save, onClose, onSaved }: Props) {
  const field = data.grades[trimester].fields.find((f) => f.key === target.field)
  const isRubric = target.index !== undefined
  const part = typeof target.index === 'number' ? field?.parts[target.index] : undefined
  const groups = data.learning[trimester] ?? []
  const [name, setName] = useState(isRubric ? part?.label ?? '' : field?.title ?? '')
  const [kind, setKind] = useState<Kind>('input')
  const [group, setGroup] = useState(groups[0]?.key ?? '')
  const [w3, setW3] = useState(String(part?.weight['3'] ?? 10))
  const [w4, setW4] = useState(String(part?.weight['4'] ?? 10))
  const [max, setMax] = useState('10')
  const [problem, setProblem] = useState('')
  const [removing, setRemoving] = useState(false)
  const existing = isRubric ? Boolean(part) : Boolean(field)
  const label = `${existing ? 'Editar' : 'Agregar'} ${isRubric ? 'rubro' : 'campo formativo'}`

  const done = (action: () => void, key: string | null) => { if (save(action)) { onSaved(key); onClose() } }
  const submit = (event: FormEvent) => {
    event.preventDefault()
    const title = name.trim()
    if (!title) return setProblem('Escribe un nombre.')
    if (!isRubric) {
      let key = target.field
      return void (save(() => { key = saveField(trimester, target.field, title) }) && (onSaved(key), onClose()))
    }
    const weight = { '3': Number(w3.replace(',', '.')), '4': Number(w4.replace(',', '.')) }
    if ([w3, w4].some((w) => w.trim() === '') || Object.values(weight).some((w) => !(w >= 0 && w <= 100))) return setProblem('Los porcentajes van de 0 a 100.')
    if (part) return done(() => saveRubric(trimester, field!.key, target.index!, { ...part, label: title, weight }), field!.key)
    const top = Number(max.replace(',', '.'))
    if ((kind === 'input' || kind === 'speed') && !(top > 0 && top <= 1000)) return setProblem('El máximo debe ser un número mayor que 0.')
    const both = <T,>(value: T): Record<Grade, T> => ({ '3': value, '4': value })
    const source: Source = kind === 'input' ? { type: 'input', col: `n-${Date.now().toString(36)}`, label: title, cap: true }
      : kind === 'speed' ? { type: 'speed', mode: `T${trimester + 1}` as 'T1' }
      : kind === 'learning' ? { type: 'learning', group }
      : { type: kind }
    const created: GradePart = { label: title, source, weight, max: both(kind === 'input' || kind === 'speed' ? top : kind === 'dictation' ? 10 : null) }
    done(() => saveRubric(trimester, field!.key, null, created), field!.key)
  }
  const remove = () => isRubric
    ? done(() => removeRubric(trimester, field!.key, target.index!), field!.key)
    : done(() => removeField(trimester, field!.key), null)

  return <div className="eval-overlay" onKeyDown={(event) => { if (event.key === 'Escape') onClose() }}>
    <form className="eval-dialog card" onSubmit={submit} noValidate role="dialog" aria-modal="true" aria-label={label}>
      <header><h2>{label}</h2><p>{trimester + 1}.º trimestre{isRubric ? ` · ${field?.title}` : ''} · para todo el grupo</p></header>
      <div className="eval-dialog-fields">
        <label className="eval-select eval-wide">Nombre<input className="eval-title" autoFocus maxLength={60} value={name} onChange={(event) => setName(event.target.value)} /></label>
        {isRubric && !part && <label className="eval-select eval-wide">De dónde sale la calificación<select value={kind} onChange={(event) => setKind(event.target.value as Kind)}>{(Object.keys(kinds) as Kind[]).map((k) => <option key={k} value={k}>{kinds[k]}</option>)}</select></label>}
        {isRubric && !part && kind === 'learning' && <label className="eval-select eval-wide">Grupo de aprendizajes<select value={group} onChange={(event) => setGroup(event.target.value)}>{groups.map((g) => <option key={g.key} value={g.key}>{g.title}</option>)}</select></label>}
        {isRubric && <>
          <label className="eval-select">Porcentaje 3.º<input className="eval-title" inputMode="decimal" value={w3} onChange={(event) => setW3(event.target.value)} /></label>
          <label className="eval-select">Porcentaje 4.º<input className="eval-title" inputMode="decimal" value={w4} onChange={(event) => setW4(event.target.value)} /></label>
          {!part && (kind === 'input' || kind === 'speed') && <label className="eval-select eval-wide">{kind === 'input' ? 'Puntos máximos' : 'Palabras por minuto para el 10'}<input className="eval-title" inputMode="decimal" value={max} onChange={(event) => setMax(event.target.value)} /></label>}
        </>}
      </div>
      {isRubric && !part && kind === 'input' && <p className="eval-note">Mientras un alumno no tenga captura en este rubro, cuenta como 0.</p>}
      {problem && <p className="eval-error" role="alert">{problem}</p>}
      {removing && <div className="eval-error" role="alert">{isRubric ? 'Se borrará este rubro y sus capturas.' : 'Se borrará el campo formativo con todos sus rubros, capturas y puntos extra.'} <Button type="button" onClick={remove}>Sí, quitar</Button></div>}
      <footer>
        {existing && !removing && <Button type="button" className="eval-remove" onClick={() => setRemoving(true)}>Quitar</Button>}
        <Button type="button" onClick={onClose}>Cancelar</Button>
        <Button variant="primary" type="submit">Guardar</Button>
      </footer>
    </form>
  </div>
}
