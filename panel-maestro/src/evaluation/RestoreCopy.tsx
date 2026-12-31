import { useRef, useState, type ChangeEvent } from 'react'
import { Upload } from 'lucide-react'
import { Button } from '../components/ui'
import { parseBackup } from './backup'
import { download } from './download'
import { getEvaluation, replaceEvaluation } from './store'
import type { EvaluationData } from './types'

/** Reemplaza la evaluación por una copia descargada. Pide confirmación y antes guarda lo actual. */
export function RestoreCopy({ onRestored }: { onRestored: () => void }) {
  const input = useRef<HTMLInputElement>(null)
  const [pending, setPending] = useState<EvaluationData | null>(null)
  const [message, setMessage] = useState('')
  const [problem, setProblem] = useState('')

  const choose = async (event: ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0]
    event.target.value = ''
    if (!file) return
    setPending(null); setMessage(''); setProblem('')
    try { setPending(parseBackup(await file.text())) }
    catch (error) { setProblem(error instanceof Error ? error.message : 'No se pudo leer el archivo.') }
  }

  const restore = () => {
    const current = getEvaluation()
    try {
      if (current) download(`antes-de-restaurar-${new Date().toISOString().slice(0, 19).replace(/:/g, '-')}.json`, current)
      replaceEvaluation(pending!)
      setPending(null); setMessage('Copia restaurada.')
      onRestored()
    } catch { setProblem('No se pudo guardar en este navegador. Los datos anteriores se conservaron.') }
  }

  return <>
    <Button onClick={() => input.current?.click()} title="Regresa los datos de una copia descargada"><Upload size={15} />Restaurar copia</Button>
    <input ref={input} className="eval-hidden" type="file" accept="application/json,.json" aria-label="Archivo de copia" onChange={choose} />
    {pending && <div className="eval-warning eval-restore" role="alert">
      La copia es del ciclo {pending.cycle}, con {pending.students.length} alumnos y {pending.events.length} cambios anotados. Reemplazará toda la evaluación de este navegador (las fotos no cambian). Antes se descargará una copia de lo actual.
      <Button onClick={restore}>Sí, restaurar</Button>
      <Button onClick={() => setPending(null)}>Cancelar</Button>
    </div>}
    {problem && <p className="eval-error eval-restore" role="alert">{problem}</p>}
    {message && <p className="eval-success eval-restore" role="status">{message}</p>}
  </>
}
