import { progressSummary, tablesAverage } from '../calc'
import { setMath } from '../edits'
import { Cell, EvalTable, format, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

const tables = Array.from({ length: 12 }, (_, i) => String(i + 1))

export function Matematicas({ data, students, save }: TabProps) {
  const { progress, operations } = data.math
  return <>
    <h2 className="eval-subtitle">Avance de habilidades (0 a 10)</h2>
    <EvalTable label="Avance de habilidades" head={<tr><NameHead />{progress.columns.map((c) => <th key={c.key}>{c.label}</th>)}<th>Final</th><th>Porcentaje</th><th>Avance</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        const summary = progressSummary(data, id)
        return <tr key={id}><StudentName student={student} everyone={data.students} />
          {progress.columns.map((c) => <td key={c.key}><Cell label={`${student.name}, ${c.label}`} value={progress.values[id]?.[c.key]} max={10} onSave={(value) => save(() => setMath('progress', id, c.key, value))} /></td>)}
          <td className="eval-result"><strong>{format(summary?.final)}</strong></td><td className="eval-result">{summary ? `${Math.round(summary.percent * 100)} %` : '—'}</td><td className="eval-result">{format(summary?.advance)}</td>
        </tr>
      })}
    </EvalTable>
    <h2 className="eval-subtitle">Operaciones básicas (0 a 10)</h2>
    <EvalTable label="Operaciones básicas" head={<tr><NameHead />{operations.columns.map((c) => <th key={c.key}>{c.label}</th>)}</tr>}>
      {students.map((student) => {
        const id = String(student.id)
        return <tr key={id}><StudentName student={student} everyone={data.students} />{operations.columns.map((c) => <td key={c.key}><Cell label={`${student.name}, ${c.label}`} value={operations.values[id]?.[c.key]} max={10} onSave={(value) => save(() => setMath('operations', id, c.key, value))} /></td>)}</tr>
      })}
    </EvalTable>
    <h2 className="eval-subtitle">Tablas de multiplicar (0 a 3)</h2>
    <p className="eval-note">El promedio (0 a 10) toma las tablas 1 a 10, como en tu formato.</p>
    <EvalTable label="Tablas de multiplicar" head={<tr><NameHead />{tables.map((t) => <th key={t}>Tabla {t}</th>)}<th>Promedio</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        return <tr key={id}><StudentName student={student} everyone={data.students} />
          {tables.map((t) => <td key={t}><Cell label={`${student.name}, tabla ${t}`} value={data.math.tables.values[id]?.[t]} max={3} onSave={(value) => save(() => setMath('tables', id, t, value))} /></td>)}
          <td className="eval-result"><strong>{format(tablesAverage(data, id))}</strong></td>
        </tr>
      })}
    </EvalTable>
  </>
}
