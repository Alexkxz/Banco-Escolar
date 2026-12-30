import { dictationGrade, dictationResult, levelLabels } from '../calc'
import { setDictation } from '../edits'
import { Cell, EvalTable, format, NoColumns, HeaderButton, type TabProps } from './shared'
import { NameHead, StudentName } from '../nameColumn'

const shortDate = (date: string) => new Date(`${date}T12:00:00`).toLocaleDateString('es-MX', { day: 'numeric', month: 'short', year: 'numeric' })

export function Dictados({ data, trimester, students, save, onEdit }: TabProps) {
  const dates = data.dictation.dates.filter((d) => d.trimester === trimester + 1)
  if (!dates.length) return <NoColumns>No hay dictados en este trimestre.</NoColumns>
  return <>
    <p className="eval-note">Captura los errores de cada dictado. El color indica el nivel: rojo requiere apoyo, amarillo cerca del estándar, verde estándar. Un dictado sin captura cuenta como 0 errores en la calificación.</p>
    <EvalTable label="Dictados de oraciones" head={<tr><NameHead />{dates.map((d, i) => <th key={d.key} title={`En el Excel: ${d.label}`}><HeaderButton name={`dictado ${i + 1}`} onClick={() => onEdit(d.key)}>Dictado {i + 1}</HeaderButton><small>{shortDate(d.date)}</small><small>{d.words} palabras</small></th>)}<th>Calificación</th></tr>}>
      {students.map((student) => {
        const id = String(student.id)
        return <tr key={id}><StudentName student={student} everyone={data.students} />
          {dates.map((d, i) => {
            const result = dictationResult(data, id, d.key)
            return <td key={d.key} className={result ? `level-${result.level}` : undefined} title={result ? `${levelLabels[result.level]}: ${Math.round(result.ratio * 100)} % de errores` : undefined}><Cell label={`${student.name}, dictado ${i + 1}, errores`} value={data.dictation.errors[id]?.[d.key]} max={d.words} integer onSave={(value) => save(() => setDictation(id, d.key, value))} /></td>
          })}
          <td className="eval-result"><strong>{format(dictationGrade(data, id, trimester))}</strong></td>
        </tr>
      })}
    </EvalTable>
  </>
}
