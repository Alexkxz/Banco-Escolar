import { useState } from 'react'
import { comprehensionSummary } from '../calc'
import { setReading } from '../edits'
import { Cell, EvalTable, format, HeaderButton, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

const aspects = ['Literal', 'Inferencial', 'Crítica']

export function Lecturas({ data, trimester, students, save, onEdit }: TabProps) {
  const all = Array.from({ length: data.comprehension.readings[trimester] ?? 0 }, (_, i) => i)
  const [only, setOnly] = useState<number | null>(null)
  /** Lecturas "Sin datos" que el maestro abrió para corregir: "alumno-lectura". */
  const [opened, setOpened] = useState<string[]>([])
  const readings = only === null || only >= all.length ? all : [only]
  const titleOf = (r: number) => data.comprehension.titles?.[`${trimester + 1}-${r + 1}`] ?? ''
  const nameOf = (r: number) => titleOf(r) || `Lectura ${r + 1}`
  return <>
    <div className="eval-filters">
    <label className="eval-select">Ver<select value={only ?? 'all'} onChange={(event) => setOnly(event.target.value === 'all' ? null : Number(event.target.value))}>
      <option value="all">Todas las lecturas</option>
      {all.map((r) => <option key={r} value={r}>Lectura {r + 1}{titleOf(r) && ` · ${titleOf(r)}`}</option>)}
    </select></label>
    <p className="eval-note">Cada aspecto se califica de 0 a 3. L = literal, I = inferencial, C = crítica. Los promedios van de 0 a 10. «Sin datos» es una lectura en 0, 0, 0: cuenta como cero en el promedio.</p>
    </div>
    <EvalTable label="Comprensión lectora" head={<>
      <tr><NameHead rowSpan={2} >Alumno · promedio</NameHead>{readings.map((r) => <th key={r} colSpan={3} scope="colgroup"><HeaderButton name={`lectura ${r + 1}`} onClick={() => onEdit(String(r))}>{nameOf(r)}</HeaderButton></th>)}<th colSpan={3} scope="colgroup">Promedio del trimestre</th></tr>
      <tr>{readings.map((r) => aspects.map((a) => <th key={`${r}${a}`} title={a}>{a[0]}</th>))}{aspects.map((a) => <th key={a}>{a}</th>)}</tr>
    </>}>
      {students.map((student) => {
        const id = String(student.id)
        const summary = comprehensionSummary(data, id, trimester)
        return <tr key={id}>
          <StudentName student={student} everyone={data.students}><strong className="eval-average" aria-label={`Promedio de ${student.name}`}>{format(summary.average)}</strong></StudentName>
          {readings.map((r) => {
            const row = data.comprehension.scores[id]?.[trimester]?.[r]
            const key = `${id}-${r}`
            if (row?.every((v) => v === 0) && !opened.includes(key)) return <td key={r} colSpan={3}><button type="button" className="eval-nodata" aria-label={`${student.name}, lectura ${r + 1}: sin datos. Corregir`} onClick={() => setOpened([...opened, key])}>Sin datos</button></td>
            return aspects.map((aspect, a) => <td key={`${r}${aspect}`}><Cell label={`${student.name}, lectura ${r + 1}, ${aspect}`} value={row?.[a]} max={3} onSave={(value) => save(() => setReading(id, trimester, r, a, value))} /></td>)
          })}
          <td className="eval-result">{format(summary.literal)}</td><td className="eval-result">{format(summary.inferential)}</td><td className="eval-result">{format(summary.critical)}</td>
        </tr>
      })}
    </EvalTable>
  </>
}
