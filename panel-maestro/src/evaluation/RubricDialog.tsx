import { useState, type FormEvent } from 'react'
import { Button } from '../components/ui'
import { removeField, removeRubric, saveField, saveRubric } from './edits'
import type { EvaluationData, Grade, GradePart, Source } from './types'

/** `index` null: rubro nuevo; sin `index`: el campo formativo (`field` null es uno nuevo). */
export type RubricTarget = { field: string | null; index?: number | null }

const kinds = {
  input: ['Captura manual', 'Libreta, proyecto, tarea, exposición…'],
  dictation: ['Dictados', 'Automático, de los errores capturados'],
  comprehension: ['Lecturas', 'Automático, de la comprensión lectora'],
  speed: ['Velocidad', 'Automático, de las palabras por minuto'],
  learning: ['Examen', 'Automático, de los aprendizajes'],
}
type Kind = keyof typeof kinds

/** Lo que suman los demás rubros del campo en cada grado. */
const others = (parts: GradePart[], skip: number | null | undefined, grade: Grade) => parts.reduce((sum, p, i) => (i === skip ? sum : sum + p.weight[grade]), 0)
const number = (text: string) => (text.trim() === '' ? NaN : Number(text.replace(',', '.')))
const round = (value: number) => Math.round(value * 100) / 100

type Props = { data: EvaluationData; trimester: number; target: RubricTarget; save: (action: () => void) => boolean; onClose: () => void; onSaved: (field: string | null) => void }

export function RubricDialog({ data, trimester, target, save, onClose, onSaved }: Props) {
  const field = data.grades[trimester].fields.find((f) => f.key === target.field)
  const isRubric = target.index !== undefined
  const part = typeof target.index === 'number' ? field?.parts[target.index] : undefined
  const groups = data.learning[trimester] ?? []
  const [name, setName] = useState(isRubric ? part?.label ?? '' : field?.title ?? '')
  const [kind, setKind] = useState<Kind>('input')
  const [group, setGroup] = useState(groups[0]?.key ?? '')
  const parts = field?.parts ?? []
  const rest = { '3': others(parts, target.index, '3'), '4': others(parts, target.index, '4') }
  // Un rubro nuevo propone lo que falta para llegar a 100.
  const start = (grade: Grade) => part?.weight[grade] ?? (rest[grade] < 100 ? round(100 - rest[grade]) : 10)
  const [w3, setW3] = useState(String(start('3')))
  const [w4, setW4] = useState(String(start('4')))
  const [same, setSame] = useState(start('3') === start('4'))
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
    const weight = { '3': number(w3), '4': number(same ? w3 : w4) }
    if (Object.values(weight).some((w) => !(w >= 0 && w <= 100))) return setProblem('Los porcentajes van de 0 a 100.')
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

  const percent = (grade: Grade, label: string, value: string, set: (text: string) => void) => {
    const total = round(rest[grade] + (number(value) || 0))
    const missing = round(100 - rest[grade])
    return <div className="eval-percent">
      <label className="eval-select">{label}<span className="eval-unit"><input className="eval-title" inputMode="decimal" value={value} onChange={(event) => set(event.target.value)} />%</span></label>
      <small className={total === 100 ? 'eval-sum' : 'eval-sum eval-sum-off'}>{same ? 'El campo' : `${grade}.º`} sumará {total} %{same && rest['3'] !== rest['4'] ? ` en 3.º y ${round(rest['4'] + (number(value) || 0))} % en 4.º` : ''}</small>
      {total !== 100 && missing > 0 && <button type="button" className="eval-mini" onClick={() => set(String(missing))}>Usar {missing} %</button>}
    </div>
  }

  return <div className="eval-overlay" onKeyDown={(event) => { if (event.key === 'Escape') onClose() }}>
    <form className={`eval-dialog card${isRubric ? ' eval-dialog-wide' : ''}${isRubric && !part ? ' eval-dialog-new' : ''}`} onSubmit={submit} noValidate role="dialog" aria-modal="true" aria-label={label}>
      <header><h2>{label}</h2><p>{isRubric && <strong>{field?.title} · </strong>}{trimester + 1}.º trimestre · para todo el grupo</p></header>
      <div className="eval-dialog-fields">
        <label className="eval-select eval-wide">Nombre<input className="eval-title" autoFocus maxLength={60} placeholder={isRubric ? 'Ej. Exposición' : 'Ej. Inglés'} value={name} onChange={(event) => setName(event.target.value)} /></label>
      </div>
      {isRubric && <div className={part ? undefined : 'eval-columns'}>
        {!part && <fieldset className="eval-block">
          <legend>¿De dónde sale la calificación?</legend>
          <div className="eval-kinds">{(Object.keys(kinds) as Kind[]).map((k) => <label key={k} className={k === kind ? 'eval-kind eval-kind-on' : 'eval-kind'}>
            <input type="radio" name="kind" value={k} checked={k === kind} onChange={() => setKind(k)} />
            <strong>{kinds[k][0]}</strong><small>{kinds[k][1]}</small>
          </label>)}</div>
        </fieldset>}
        <div>
        {!part && kind === 'learning' && <label className="eval-select eval-block">Grupo de aprendizajes<select value={group} onChange={(event) => setGroup(event.target.value)}>{groups.map((g) => <option key={g.key} value={g.key}>{g.title}</option>)}</select></label>}
        {!part && (kind === 'input' || kind === 'speed') && <label className="eval-select eval-block">{kind === 'input' ? 'Puntos máximos' : 'Palabras por minuto para el 10'}<input className="eval-title" inputMode="decimal" value={max} onChange={(event) => setMax(event.target.value)} />
          <small>{kind === 'input' ? 'El puntaje de cada alumno se convierte a 0-10. Mientras no tenga captura, cuenta como 0.' : 'Con esa velocidad o más, el alumno obtiene 10.'}</small></label>}
        <fieldset className="eval-block">
          <legend>¿Cuánto vale en la calificación?</legend>
          <label className="eval-check"><input type="checkbox" checked={same} onChange={(event) => { setSame(event.target.checked); setW4(w3) }} />Vale lo mismo en 3.º y 4.º</label>
          <div className="eval-percents">
            {percent('3', same ? 'Porcentaje' : 'Porcentaje 3.º', w3, setW3)}
            {!same && percent('4', 'Porcentaje 4.º', w4, setW4)}
          </div>
        </fieldset>
        </div>
      </div>}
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
