import { useState } from 'react'
import { learningAverage } from '../calc'
import { setLearning } from '../edits'
import { Cell, EvalTable, format, NoColumns, StudentName, type TabProps } from './shared'

export function Aprendizajes({ data, grade, trimester, students, save }: TabProps) {
  const groups = data.learning[trimester] ?? []
  const [selected, setSelected] = useState('')
  const group = groups.find((g) => g.key === selected) ?? groups[0]
  if (!group) return <NoColumns>No hay aprendizajes en este trimestre.</NoColumns>
  const items = group.items[grade === 4 ? '4' : '3']
  return <>
    <label className="eval-select">Campo formativo<select value={group.key} onChange={(event) => setSelected(event.target.value)}>{groups.map((g) => <option key={g.key} value={g.key}>{g.title}</option>)}</select></label>
    <p className="eval-note">Cada aprendizaje se califica de 0 a 3. El promedio va de 0 a 10 y alimenta el examen en Calificaciones.</p>
    {items.length === 0 ? <NoColumns>No hay aprendizajes definidos para este grado.</NoColumns> : <EvalTable label={`Aprendizajes: ${group.title}`} head={<tr><th className="eval-name">Alumno</th>{items.map((i) => <th key={i.key} className="eval-long">{i.label}</th>)}<th>Promedio</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        return <tr key={id}><StudentName student={student} />
          {items.map((i) => <td key={i.key}><Cell label={`${student.name}, ${i.label}`} value={group.values[id]?.[i.key]} max={3} onSave={(value) => save(() => setLearning(trimester, group.key, id, i.key, value))} /></td>)}
          <td className="eval-result"><strong>{format(learningAverage(data, trimester, group.key, id))}</strong></td>
        </tr>
      })}
    </EvalTable>}
  </>
}
