import { useEffect, useState, type KeyboardEvent, type ReactNode } from 'react'
import type { EvaluationData, EvaluationStudent } from '../types'

export interface TabProps {
  data: EvaluationData
  grade: number
  trimester: number
  students: EvaluationStudent[]
  /** Grados activos, para las pestañas que arman su propio bloque por grado. */
  grades: number[]
  /** Ejecuta un guardado y muestra el error si no se pudo. */
  save: (action: () => void) => boolean
  /** Abre la corrección de una columna desde su encabezado. */
  onEdit: (key: string) => void
}

export const format = (value: number | null | undefined, digits = 1) => (typeof value === 'number' ? String(Number(value.toFixed(digits))) : '—')

type CellProps = { label: string; value: number | null | undefined; min?: number; max: number; integer?: boolean; onSave: (value: number | null) => boolean }

/** Celda editable: guarda al salir o con Enter. Vacío significa sin dato, distinto de cero. */
export function Cell({ label, value, min = 0, max, integer = false, onSave }: CellProps) {
  const stored = typeof value === 'number' ? String(value) : ''
  const [text, setText] = useState(stored)
  const [error, setError] = useState('')
  useEffect(() => { setText(stored); setError('') }, [stored])
  const commit = () => {
    const clean = text.trim().replace(',', '.')
    const next = clean === '' ? null : Number(clean)
    if (next !== null && (!/^-?\d+(\.\d+)?$/.test(clean) || next < min || next > max || (integer && !Number.isInteger(next)))) {
      setError(`Escribe un número ${integer ? 'entero ' : ''}de ${min} a ${max}, o deja vacío.`)
      return
    }
    setError('')
    if (next === (value ?? null)) { setText(stored); return }
    if (!onSave(next)) setText(stored)
  }
  const keyDown = (event: KeyboardEvent<HTMLInputElement>) => {
    if (event.key === 'Enter') commit()
    if (event.key === 'Escape') { setText(stored); setError('') }
  }
  return <span className="eval-cell">
    <input aria-label={label} aria-invalid={error ? true : undefined} title={error || undefined} inputMode="decimal" value={text} onChange={(event) => setText(event.target.value)} onBlur={commit} onKeyDown={keyDown} />
    {error && <small role="alert">{error}</small>}
  </span>
}

export function EvalTable({ label, head, children }: { label: string; head: ReactNode; children: ReactNode }) {
  return <div className="eval-table-scroll" role="region" aria-label={label} tabIndex={0}><table className="eval-table"><thead>{head}</thead><tbody>{children}</tbody></table></div>
}

export const StudentName = ({ student }: { student: EvaluationStudent }) => <th scope="row" className="eval-name"><span>{student.id}</span>{student.name}</th>

export const NoColumns = ({ children }: { children: ReactNode }) => <p className="eval-note">{children}</p>

export const HeaderButton = ({ name, onClick, children }: { name: string; onClick: () => void; children: ReactNode }) => <button type="button" className="eval-head" aria-label={`Editar ${name}`} title="Editar o quitar" onClick={onClick}>{children} <span aria-hidden="true">✎</span></button>
