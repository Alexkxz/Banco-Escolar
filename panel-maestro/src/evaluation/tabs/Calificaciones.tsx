import { useState } from 'react'
import { Plus } from 'lucide-react'
import { Button } from '../../components/ui'
import { fieldResults, trimesterAverage } from '../calc'
import { setGradeValue, setMax, setWeight } from '../edits'
import { RubricDialog, type RubricTarget } from '../RubricDialog'
import type { Grade, GradeField, GradePart, Source } from '../types'
import { Cell, EvalTable, format, NoColumns, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

/** «Saberes y pensamiento científico» → «Saberes»; el nombre completo queda en la tabla. */
const shortTitle = (title: string) => (title.startsWith('De lo humano') ? 'De lo humano' : title.split(/,| y /)[0])

type Input = Extract<Source, { type: 'input' }>

/** Columnas de captura de un rubro, con su máximo para el grado (`null`: se ajusta al mejor del grado). */
function inputsOf(part: GradePart, grade: Grade) {
  const sources: Input[] = part.source.type === 'input' ? [part.source] : part.source.type === 'average' ? part.source.parts : []
  return sources.map((source) => {
    const scale = source.scale?.[grade]
    const max = scale === 'M' ? null : scale ?? source.max?.[grade] ?? part.max[grade] ?? 10
    return { col: source.col, label: source.label, max }
  })
}

export function Calificaciones({ data, trimester, students, grades: active, save }: TabProps) {
  const [view, setView] = useState('resumen')
  const [wholeGroup, setWholeGroup] = useState(true)
  const [target, setTarget] = useState<RubricTarget | null>(null)
  const grades = data.grades[trimester]
  if (!grades) return <NoColumns>No hay calificaciones configuradas para este trimestre.</NoColumns>
  const fields = view === 'todos' ? grades.fields : grades.fields.filter((f) => f.key === view)
  const summary = view === 'resumen' || (view !== 'todos' && !fields.length)
  const shown = summary ? 'resumen' : view

  return <>
    <div className="eval-grade-bar">
      <div className="eval-segment eval-views" role="group" aria-label="Campo formativo">
        {[{ key: 'resumen', title: 'Resumen' }, ...grades.fields, { key: 'todos', title: 'Todos' }].map((f) => <button key={f.key} type="button" title={f.title} aria-label={f.title} aria-pressed={shown === f.key} onClick={() => setView(f.key)}>{shortTitle(f.title)}</button>)}
      </div>
      <Button onClick={() => setTarget({ field: null })}><Plus size={15} />Agregar campo</Button>
    {!summary && <div className="eval-scope">
      <span title="Porcentajes y máximos">Cambios a:</span>
      <div className="eval-segment" role="group" aria-label="Aplicar cambios a">
        <button type="button" aria-pressed={wholeGroup} onClick={() => setWholeGroup(true)}>Todo el grupo</button>
        <button type="button" aria-pressed={!wholeGroup} onClick={() => setWholeGroup(false)}>Solo ese grado</button>
      </div>
    </div>}
    </div>
    {active.map((grade) => {
      const key: Grade = grade === 4 ? '4' : '3'
      const to: Grade[] = wholeGroup ? ['3', '4'] : [key]
      const rows = students.filter((s) => s.grade === grade)
      return <section key={grade} aria-label={`${grade}.º grado`}>
        <h2 className="eval-subtitle">{grade}.º grado</h2>
        {summary ? <Summary data={data} trimester={trimester} rows={rows} />
          : <EvalTable label={`Calificaciones de ${grade}.º grado`} head={<>
            <tr>
              <NameHead rowSpan={3} />
              {fields.map((f) => <FieldHead key={f.key} field={f} grade={key} onEdit={() => setTarget({ field: f.key })} onAdd={() => setTarget({ field: f.key, index: null })} />)}
              <th rowSpan={3} className="eval-narrow">Promedio</th>
            </tr>
            <tr>{fields.map((f) => [
              ...f.parts.map((part, i) => <th key={`${f.key}-${i}`} colSpan={inputsOf(part, key).length + 1} className="eval-group-start eval-rubro">
                <button type="button" className="eval-head eval-wrap" aria-label={`Editar rubro ${part.label} de ${f.title}`} onClick={() => setTarget({ field: f.key, index: i })}>{part.label} <span aria-hidden="true">✎</span></button>
                <span className="eval-weight"><Cell label={`Porcentaje de ${part.label}, ${f.title}, ${grade}.º`} value={part.weight[key]} max={100} onSave={(v) => v !== null && save(() => setWeight(trimester, f.key, i, to, v))} />%</span>
              </th>),
              <th key={`${f.key}-extra`} rowSpan={2} className={f.parts.length ? 'eval-narrow' : 'eval-narrow eval-group-start'}>Extra</th>,
              <th key={`${f.key}-grade`} rowSpan={2} className="eval-narrow">Calif.</th>,
            ])}</tr>
            <tr>{fields.flatMap((f) => f.parts.flatMap((part, i) => [
              ...inputsOf(part, key).map((input, n) => <th key={`${f.key}-${i}-${input.col}`} className={n ? undefined : 'eval-group-start'}>{part.source.type === 'average' ? input.label : 'Puntos'}
                {input.max === null ? <small>sobre el mejor</small> : <span className="eval-weight">de<Cell label={`Máximo de ${input.label}, ${f.title}, ${grade}.º`} value={input.max} min={1} max={1000} onSave={(v) => v !== null && save(() => setMax(trimester, f.key, i, input.col, to, v))} /></span>}
              </th>),
              <th key={`${f.key}-${i}-score`} className={inputsOf(part, key).length ? undefined : 'eval-group-start'}>0-10
                {part.source.type === 'speed' && <span className="eval-weight">10 =<Cell label={`Palabras por minuto para el 10, ${f.title}, ${grade}.º`} value={part.max[key]} min={1} max={1000} onSave={(v) => v !== null && save(() => setMax(trimester, f.key, i, null, to, v))} /></span>}
              </th>,
            ]))}</tr>
          </>}>
            {rows.map((student) => {
              const id = String(student.id)
              const results = fieldResults(data, trimester, id)
              return <tr key={id}>
                <StudentName student={student} everyone={data.students} />
                {fields.map((f) => {
                  const result = results[grades.fields.indexOf(f)]
                  return [
                    ...f.parts.flatMap((part, i) => [
                      ...inputsOf(part, key).map((input, n) => <td key={`${f.key}-${i}-${input.col}`} className={n ? undefined : 'eval-group-start'}><Cell label={`${student.name}, ${f.title}, ${input.label}`} value={grades.inputs[id]?.[input.col]} max={input.max ?? 1000} onSave={(v) => save(() => setGradeValue('GRADE_INPUT', trimester, id, input.col, v))} /></td>),
                      <td key={`${f.key}-${i}-score`} className={`eval-result${inputsOf(part, key).length ? '' : ' eval-group-start'}`}>{format(result.parts[i].score)}</td>,
                    ]),
                    <td key={`${f.key}-extra`} className={f.parts.length ? undefined : 'eval-group-start'}><Cell label={`${student.name}, ${f.title}, puntos extra`} value={grades.extra[id]?.[f.key]} min={-100} max={100} onSave={(v) => save(() => setGradeValue('EXTRA', trimester, id, f.key, v))} /></td>,
                    <td key={`${f.key}-grade`} className="eval-result eval-final" title={result.missing.length ? `Falta: ${result.missing.join(', ')}` : undefined}>{format(result.grade)}</td>,
                  ]
                })}
                <td className="eval-result eval-final">{format(trimesterAverage(data, trimester, id))}</td>
              </tr>
            })}
          </EvalTable>}
      </section>
    })}
    {target && <RubricDialog data={data} trimester={trimester} target={target} save={save} onClose={() => setTarget(null)} onSaved={(field) => setView(field ?? 'resumen')} />}
  </>
}

function FieldHead({ field, grade, onEdit, onAdd }: { field: GradeField; grade: Grade; onEdit: () => void; onAdd: () => void }) {
  const total = field.parts.reduce((sum, p) => sum + p.weight[grade], 0)
  const columns = field.parts.reduce((sum, p) => sum + inputsOf(p, grade).length + 1, 0) + 2
  return <th colSpan={columns} className="eval-group-start eval-field-head">
    <div>
      <button type="button" className="eval-head" aria-label={`Editar campo ${field.title}`} onClick={onEdit}>{field.title} <span aria-hidden="true">✎</span></button>
      <span className={total === 100 ? 'eval-total' : 'eval-total eval-total-off'}>Suma {format(total)} %{total === 100 ? '' : ' · debe ser 100'}</span>
      <button type="button" className="eval-mini" aria-label={`Agregar rubro a ${field.title}`} onClick={onAdd}>+ Rubro</button>
    </div>
  </th>
}

/** Como la hoja CALIFICACIONES: campos del trimestre y promedio de los tres trimestres. */
function Summary({ data, trimester, rows }: Pick<TabProps, 'data' | 'trimester'> & { rows: TabProps['students'] }) {
  const fields = data.grades[trimester].fields
  return <EvalTable label="Resumen de calificaciones" head={<tr><NameHead />{fields.map((f) => <th key={f.key} className="eval-long">{f.title}</th>)}<th>Promedio</th>{[1, 2, 3].map((t) => <th key={t}>{t}.º trim.</th>)}</tr>}>
    {rows.map((student) => {
      const id = String(student.id)
      const results = fieldResults(data, trimester, id)
      return <tr key={id}>
        <StudentName student={student} everyone={data.students} />
        {fields.map((f, i) => <td key={f.key} className="eval-result">{format(results[i].grade)}</td>)}
        <td className="eval-result eval-final">{format(trimesterAverage(data, trimester, id))}</td>
        {[0, 1, 2].map((t) => <td key={t} className="eval-result">{format(trimesterAverage(data, t, id))}</td>)}
      </tr>
    })}
  </EvalTable>
}
