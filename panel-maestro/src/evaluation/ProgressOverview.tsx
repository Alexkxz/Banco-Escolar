/** Avance por alumno con los datos capturados en Evaluación (solo lectura). */
import { useState } from 'react'
import { comprehensionSummary, dictationGrade, levelLabels, speedLevel, trimesterAverage, average } from './calc'
import { NameHead, StudentName } from './nameColumn'
import { EvalTable, format } from './tabs/shared'
import type { EvaluationData } from './types'
import './evaluation.css'

const trimesters = [0, 1, 2]

/** `null` cuando ese trimestre no tiene capturas propias del alumno: no se arrastra el anterior. */
function dictationOf(data: EvaluationData, id: string, t: number) {
  const captured = data.dictation.dates.some((d) => d.trimester === t + 1 && typeof data.dictation.errors[id]?.[d.key] === 'number')
  return captured ? dictationGrade(data, id, t) : null
}

function Trend({ values }: { values: number[] }) {
  if (values.length < 2) return null
  const low = Math.min(...values), span = Math.max(...values) - low || 1
  const points = values.map((v, i) => `${(i / (values.length - 1)) * 76 + 2},${22 - ((v - low) / span) * 18}`).join(' ')
  return <svg className="eval-trend" viewBox="0 0 80 24" role="img" aria-label={`Palabras por minuto: ${values.join(', ')}`}><polyline points={points} /></svg>
}

function Scores({ values }: { values: (number | null)[] }) {
  return <>{values.map((value, t) => <td key={t} className={`eval-result${t === 0 ? ' eval-group-start' : ''}${value !== null && value < 6 ? ' level-RA' : ''}`}>{format(value)}</td>)}</>
}

export function ProgressOverview({ data }: { data: EvaluationData }) {
  const [grade, setGrade] = useState(0)
  const grades = [...new Set(data.students.map((s) => s.grade))].sort()
  const students = data.students.filter((s) => !grade || s.grade === grade)
  const rows = students.map((student) => {
    const id = String(student.id)
    const speed = data.speed.dates.flatMap((d) => { const v = data.speed.values[id]?.[d.key]; return typeof v === 'number' ? [v] : [] })
    return {
      student, speed,
      reading: trimesters.map((t) => comprehensionSummary(data, id, t).average),
      dictation: trimesters.map((t) => dictationOf(data, id, t)),
      general: trimesters.map((t) => trimesterAverage(data, t, id)),
    }
  })
  const column = (key: 'reading' | 'dictation' | 'general') => trimesters.map((t) => average(rows.map((r) => r[key][t])))
  const groupSpeed = average(rows.map((r) => r.speed.at(-1)))

  return <>
    <div className="eval-grade-bar">
      <div className="eval-segment" role="group" aria-label="Grado a mostrar">
        {[0, ...grades].map((g) => <button key={g} type="button" aria-pressed={grade === g} onClick={() => setGrade(g)}>{g ? `${g}.º grado` : 'Todo el grupo'}</button>)}
      </div>
      <p className="eval-note">Datos de Evaluación. En rojo: menos de 6. «—»: sin capturas.</p>
    </div>
    <EvalTable label="Avance por alumno" head={<>
      <tr><NameHead rowSpan={2} /><th colSpan={4} className="eval-group-start">Velocidad (palabras por minuto)</th><th colSpan={3} className="eval-group-start">Comprensión lectora</th><th colSpan={3} className="eval-group-start">Dictados</th><th colSpan={3} className="eval-group-start">Promedio de calificaciones</th></tr>
      <tr><th className="eval-group-start">Avance</th><th>Último</th><th>Cambio</th><th>Nivel</th>{['r', 'd', 'g'].flatMap((key) => trimesters.map((t) => <th key={key + t} className={t === 0 ? 'eval-group-start' : undefined}>{t + 1}.º</th>))}</tr>
    </>}>
      {rows.map((row) => {
        const id = String(row.student.id)
        const last = row.speed.at(-1) ?? null
        const change = row.speed.length > 1 ? last! - row.speed[0] : null
        const level = speedLevel(data, id, last)
        return <tr key={id}>
          <StudentName student={row.student} everyone={data.students} />
          <td className="eval-group-start"><Trend values={row.speed} /></td>
          <td className="eval-result"><strong>{format(last, 0)}</strong></td>
          <td className={change === null ? 'eval-result' : change < 0 ? 'eval-result eval-down' : 'eval-result eval-up'}>{change === null ? '—' : `${change > 0 ? '▲ ' : change < 0 ? '▼ ' : ''}${Math.abs(change)}`}</td>
          <td>{level ? <span className={`eval-level level-${level}`}>{levelLabels[level]}</span> : '—'}</td>
          <Scores values={row.reading} /><Scores values={row.dictation} /><Scores values={row.general} />
        </tr>
      })}
      <tr className="eval-group-row">
        <th scope="row" className="eval-name"><div className="eval-namebox"><em>Promedio</em></div></th>
        <td className="eval-group-start" /><td className="eval-result"><strong>{format(groupSpeed, 0)}</strong></td><td /><td />
        <Scores values={column('reading')} /><Scores values={column('dictation')} /><Scores values={column('general')} />
      </tr>
    </EvalTable>
  </>
}
