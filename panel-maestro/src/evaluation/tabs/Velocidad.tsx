import { levelLabels, speedForecast, speedLast, speedLevel } from '../calc'
import { setSpeed, setSpeedMissing } from '../edits'
import { Cell, EvalTable, format, NoColumns, HeaderButton, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

export function Velocidad({ data, grade, trimester, students, save, onEdit }: TabProps) {
  const dates = data.speed.dates.filter((d) => d.trimester === trimester + 1)
  const [ra, ce, e] = data.speed.levels[grade === 4 ? '4' : '3']
  if (!dates.length) return <NoColumns>No hay fechas de medición en este trimestre.</NoColumns>
  return <>
    <p className="eval-note">Palabras por minuto. Requiere apoyo: menos de {ra}. Cerca del estándar: {ra} a {ce}. Estándar: {ce + 1} a {e}. Avanzado: más de {e}. La proyección es el valor que se usa en la calificación. Escribe «-» o «/» si ese día no hubo medición: no se toma en cuenta.</p>
    <EvalTable label="Velocidad lectora" head={<tr><NameHead />{dates.map((d) => <th key={d.key}><HeaderButton name={`medición ${d.label}`} onClick={() => onEdit(d.key)}>{d.label}</HeaderButton></th>)}<th>Último</th><th>Proyección</th><th>Nivel (proyección)</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        const forecast = speedForecast(data, id, `T${trimester + 1}` as 'T1' | 'T2' | 'T3')
        const level = speedLevel(data, id, forecast)
        return <tr key={id}><StudentName student={student} everyone={data.students} />
          {dates.map((d) => <td key={d.key}><Cell label={`${student.name}, ${d.label}`} value={data.speed.values[id]?.[d.key]} max={400} integer missing={data.speed.values[id]?.[d.key] === null} onMissing={() => save(() => setSpeedMissing(id, d.key))} onSave={(value) => save(() => setSpeed(id, d.key, value))} /></td>)}
          <td className="eval-result">{format(speedLast(data, id), 0)}</td><td className="eval-result"><strong>{format(forecast, 0)}</strong></td>
          <td>{level ? <span className={`eval-level level-${level}`}>{levelLabels[level]}</span> : '—'}</td>
        </tr>
      })}
    </EvalTable>
  </>
}
