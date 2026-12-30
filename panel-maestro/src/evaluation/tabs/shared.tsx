import { useEffect, useRef, useState, type KeyboardEvent, type ReactNode } from 'react'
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

type CellProps = { label: string; value: number | null | undefined; min?: number; max: number; integer?: boolean; onSave: (value: number | null) => boolean; /** Marcado «sin dato» a propósito. */ missing?: boolean; onMissing?: () => boolean }

/** Celda de la derecha (o izquierda); al final del renglón sigue con el siguiente alumno. */
function moveAcross(input: HTMLInputElement, step: number) {
  const list = [...(input.closest('tbody')?.querySelectorAll('input') ?? [])]
  list[list.indexOf(input) + step]?.focus()
}

/** Pasa al mismo dato del alumno anterior o siguiente (la etiqueta es «alumno, columna»). */
function move(input: HTMLInputElement, step: number) {
  const column = (element: Element) => element.getAttribute('aria-label')?.replace(/^[^,]*/, '')
  // Solo entre alumnos: los porcentajes y máximos del encabezado no se recorren.
  const list = [...(input.closest('tbody')?.querySelectorAll('input') ?? [])].filter((other) => column(other) === column(input))
  list[list.indexOf(input) + step]?.focus()
}

/** Celda editable: guarda al salir o con Enter. Vacío significa sin dato, distinto de cero. */
export function Cell({ label, value, min = 0, max, integer = false, onSave, missing = false, onMissing }: CellProps) {
  const stored = typeof value === 'number' ? String(value) : missing ? '-' : ''
  const [text, setText] = useState(stored)
  const [error, setError] = useState('')
  useEffect(() => { setText(stored); setError('') }, [stored])
  const commit = () => {
    const clean = text.trim().replace(',', '.')
    if (onMissing && (clean === '-' || clean === '/')) {
      setError('')
      if (missing || !onMissing()) setText(stored)
      else setText('-')
      return
    }
    const next = clean === '' ? null : Number(clean)
    if (next !== null && (!/^-?\d+(\.\d+)?$/.test(clean) || next < min || next > max || (integer && !Number.isInteger(next)))) {
      setError(`Escribe un número ${integer ? 'entero ' : ''}de ${min} a ${max}, o deja vacío.`)
      return
    }
    setError('')
    if (next === (value ?? null) && !(missing && clean === '')) { setText(stored); return }
    if (!onSave(next)) setText(stored)
  }
  const keyDown = (event: KeyboardEvent<HTMLInputElement>) => {
    if (event.key === 'Enter') { commit(); moveAcross(event.currentTarget, event.shiftKey ? -1 : 1) }
    if (event.key === 'ArrowDown' || event.key === 'ArrowUp') { event.preventDefault(); move(event.currentTarget, event.key === 'ArrowUp' ? -1 : 1) }
    if (event.key === 'Escape') { setText(stored); setError('') }
  }
  return <span className="eval-cell">
    <input aria-label={label} aria-invalid={error ? true : undefined} title={error || undefined} inputMode="decimal" value={text} onChange={(event) => setText(event.target.value)} onBlur={commit} onFocus={(event) => event.target.select()} onKeyDown={keyDown} />
    {error && <small role="alert">{error}</small>}
  </span>
}

/**
 * La rueda mueve la tabla de lado. Sobre los nombres, o ya en el extremo, hace lo de siempre (subir y bajar).
 */
function wheelSideways(box: HTMLElement, event: WheelEvent) {
  if (event.ctrlKey || event.shiftKey || Math.abs(event.deltaX) >= Math.abs(event.deltaY)) return
  if ((event.target as Element).closest('.eval-name')) return
  const end = box.scrollWidth - box.clientWidth
  if (end <= 0 || (event.deltaY < 0 ? box.scrollLeft <= 0 : box.scrollLeft >= end - 1)) return
  event.preventDefault()
  // Firefox puede medir la rueda en renglones en lugar de pixeles.
  box.scrollLeft += event.deltaY * (event.deltaMode === 1 ? 40 : 1)
}

export function EvalTable({ label, head, children }: { label: string; head: ReactNode; children: ReactNode }) {
  const box = useRef<HTMLDivElement>(null)
  useEffect(() => {
    const element = box.current!
    const wheel = (event: WheelEvent) => wheelSideways(element, event)
    // Sin `passive: false` el navegador no deja detener el desplazamiento vertical.
    element.addEventListener('wheel', wheel, { passive: false })
    return () => element.removeEventListener('wheel', wheel)
  }, [])
  return <div ref={box} className="eval-table-scroll" role="region" aria-label={label} tabIndex={0}><table className="eval-table"><thead>{head}</thead><tbody>{children}</tbody></table></div>
}


export const NoColumns = ({ children }: { children: ReactNode }) => <p className="eval-note">{children}</p>

export const HeaderButton = ({ name, onClick, children }: { name: string; onClick: () => void; children: ReactNode }) => <button type="button" className="eval-head" aria-label={`Editar ${name}`} title="Editar o quitar" onClick={onClick}>{children} <span aria-hidden="true">✎</span></button>
