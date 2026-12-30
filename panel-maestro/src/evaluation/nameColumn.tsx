/** Columna de alumno que se ensancha arrastrando su borde; el ancho se recuerda en este navegador. */
import { useSyncExternalStore, type KeyboardEvent, type PointerEvent, type ReactNode } from 'react'
import { shortName, type NameDetail } from './names'
import type { EvaluationStudent } from './types'

const KEY = 'panel-evaluation-name-width'
const MIN = 145, MAX = 420
const listeners = new Set<() => void>()
const clamp = (width: number) => Math.min(MAX, Math.max(MIN, Math.round(width)))

const read = () => clamp(Number(localStorage.getItem(KEY)) || (window.innerWidth <= 800 ? 150 : 330))
function write(width: number) {
  try { localStorage.setItem(KEY, String(clamp(width))) } catch { /* sin almacenamiento, se queda el ancho actual */ }
  listeners.forEach((listener) => listener())
}
const useWidth = () => useSyncExternalStore((listener) => { listeners.add(listener); return () => { listeners.delete(listener) } }, read)

const detailFor = (width: number): NameDetail => (width < 170 ? 1 : width < 250 ? 2 : width < 320 ? 3 : 4)

export function NameHead({ rowSpan, children = 'Alumno' }: { rowSpan?: number; children?: ReactNode }) {
  const width = useWidth()
  const drag = (event: PointerEvent) => {
    event.preventDefault()
    const from = event.clientX
    // Con la letra agrandada, un pixel de pantalla vale menos en la tabla.
    const zoom = Number(document.documentElement.style.getPropertyValue('--text-zoom')) || 1
    const move = (next: globalThis.PointerEvent) => write(width + (next.clientX - from) / zoom)
    const stop = () => { window.removeEventListener('pointermove', move); window.removeEventListener('pointerup', stop) }
    window.addEventListener('pointermove', move)
    window.addEventListener('pointerup', stop)
  }
  const keys = (event: KeyboardEvent) => {
    if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight') return
    event.preventDefault()
    write(width + (event.key === 'ArrowLeft' ? -20 : 20))
  }
  return <th className="eval-name" rowSpan={rowSpan}>
    <div className="eval-namebox" style={{ width }}>{children}</div>
    <span className="eval-resize" role="separator" tabIndex={0} aria-orientation="vertical" aria-label="Ancho de la columna de alumno" aria-valuenow={width} aria-valuemin={MIN} aria-valuemax={MAX} title="Arrastra para cambiar el ancho" onPointerDown={drag} onKeyDown={keys} />
  </th>
}

export function StudentName({ student, everyone, children }: { student: EvaluationStudent; everyone: EvaluationStudent[]; children?: ReactNode }) {
  const width = useWidth()
  return <th scope="row" className="eval-name" title={student.name}>
    <div className="eval-namebox" style={{ width }}>
      <span>{student.id}</span>
      <em>{shortName(student.name, everyone.map((s) => s.name), detailFor(width))}</em>
      {children}
    </div>
  </th>
}
