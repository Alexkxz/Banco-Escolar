import { useState, type FormEvent } from 'react'
import { Plus } from 'lucide-react'
import { Button } from '../../components/ui'
import { learningAverage } from '../calc'
import { removeItem, saveItem, setLearning } from '../edits'
import type { Grade } from '../types'
import { Cell, EvalTable, format, HeaderButton, NoColumns, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

export function Aprendizajes({ data, grade, trimester, students, save }: TabProps) {
  const groups = data.learning[trimester] ?? []
  const [selected, setSelected] = useState('')
  /** Aprendizaje abierto en la ventana: `key` null es uno nuevo. */
  const [target, setTarget] = useState<{ key: string | null } | null>(null)
  const group = groups.find((g) => g.key === selected) ?? groups[0]
  if (!group) return <NoColumns>No hay aprendizajes en este trimestre.</NoColumns>
  const key: Grade = grade === 4 ? '4' : '3'
  const items = group.items[key]
  return <>
    <div className="eval-filters">
      <label className="eval-select">Campo formativo<select value={group.key} onChange={(event) => setSelected(event.target.value)}>{groups.map((g) => <option key={g.key} value={g.key}>{g.title}</option>)}</select></label>
      <Button onClick={() => setTarget({ key: null })} aria-label={`Agregar aprendizaje en ${grade}.º`}><Plus size={15} />Agregar aprendizaje</Button>
      <p className="eval-note">Cada aprendizaje se califica de 0 a 3. El promedio va de 0 a 10 y alimenta el examen en Calificaciones.</p>
    </div>
    {items.length === 0 ? <NoColumns>No hay aprendizajes definidos para este grado.</NoColumns> : <EvalTable label={`Aprendizajes: ${group.title}`} head={<tr><NameHead />{items.map((i) => <th key={i.key} className="eval-long"><HeaderButton name={`aprendizaje ${i.label}`} onClick={() => setTarget({ key: i.key })}>{i.label}</HeaderButton></th>)}<th>Promedio</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        return <tr key={id}><StudentName student={student} everyone={data.students} />
          {items.map((i) => <td key={i.key}><Cell label={`${student.name}, ${i.label}`} value={group.values[id]?.[i.key]} max={3} onSave={(value) => save(() => setLearning(trimester, group.key, id, i.key, value))} /></td>)}
          <td className="eval-result"><strong>{format(learningAverage(data, trimester, group.key, id))}</strong></td>
        </tr>
      })}
    </EvalTable>}
    {target && <ItemDialog title={items.find((i) => i.key === target.key)?.label} context={`${trimester + 1}.º trimestre · ${group.title} · ${grade}.º grado`} other={key === '3' ? '4' : '3'} onClose={() => setTarget(null)}
      onSave={(label, both) => save(() => saveItem(trimester, group.key, both ? ['3', '4'] : [key], target.key, label))}
      onRemove={() => save(() => removeItem(trimester, group.key, key, target.key!))} />}
  </>
}

type DialogProps = { title?: string; context: string; other: Grade; onSave: (label: string, both: boolean) => boolean; onRemove: () => boolean; onClose: () => void }

function ItemDialog({ title, context, other, onSave, onRemove, onClose }: DialogProps) {
  const existing = title !== undefined
  const [label, setLabel] = useState(title ?? '')
  const [both, setBoth] = useState(false)
  const [problem, setProblem] = useState('')
  const [removing, setRemoving] = useState(false)
  const heading = `${existing ? 'Editar' : 'Agregar'} aprendizaje`
  const submit = (event: FormEvent) => {
    event.preventDefault()
    if (!label.trim()) return setProblem('Escribe el aprendizaje.')
    if (onSave(label.trim(), both)) onClose()
  }
  return <div className="eval-overlay" onKeyDown={(event) => { if (event.key === 'Escape') onClose() }}>
    <form className="eval-dialog card" onSubmit={submit} noValidate role="dialog" aria-modal="true" aria-label={heading}>
      <header><h2>{heading}</h2><p>{context}</p></header>
      <div className="eval-dialog-fields">
        <label className="eval-select eval-wide">Aprendizaje<input className="eval-title" autoFocus maxLength={160} value={label} onChange={(event) => setLabel(event.target.value)} /></label>
        {!existing && <label className="eval-check eval-wide"><input type="checkbox" checked={both} onChange={(event) => setBoth(event.target.checked)} />Agregarlo también en {other}.º grado</label>}
      </div>
      {problem && <p className="eval-error" role="alert">{problem}</p>}
      {removing && <div className="eval-error" role="alert">Se borrará esta columna y lo capturado en ella. <Button type="button" onClick={() => { if (onRemove()) onClose() }}>Sí, quitar</Button></div>}
      <footer>
        {existing && !removing && <Button type="button" className="eval-remove" onClick={() => setRemoving(true)}>Quitar</Button>}
        <Button type="button" onClick={onClose}>Cancelar</Button>
        <Button variant="primary" type="submit">Guardar</Button>
      </footer>
    </form>
  </div>
}
