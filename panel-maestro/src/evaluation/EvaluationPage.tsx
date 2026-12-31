import { useState, type ComponentType } from 'react'
import { Download } from 'lucide-react'
import { Button, Card, EmptyState, PageHeader } from '../components/ui'
import { useEvaluation } from './store'
import { eventFiles, terminalFiles } from './terminal'
import type { TabProps } from './tabs/shared'
import { Lecturas } from './tabs/Lecturas'
import { Velocidad } from './tabs/Velocidad'
import { Dictados } from './tabs/Dictados'
import { Matematicas } from './tabs/Matematicas'
import { Aprendizajes } from './tabs/Aprendizajes'
import { Calificaciones } from './tabs/Calificaciones'
import { AddColumn, type AddKind } from './AddColumn'
import { Asignaturas } from './tabs/Asignaturas'
import { Comparar } from './tabs/Comparar'
import { RestoreCopy } from './RestoreCopy'
import { download } from './download'
import './evaluation.css'

/** `perGrade`: la tabla cambia según el grado, así que cada grado activo va en su propio bloque. */
const tabs: { key: string; label: string; view: ComponentType<TabProps>; perGrade: boolean }[] = [
  { key: 'lecturas', label: 'Lecturas', view: Lecturas, perGrade: false },
  { key: 'velocidad', label: 'Velocidad', view: Velocidad, perGrade: true },
  { key: 'dictados', label: 'Dictados', view: Dictados, perGrade: false },
  { key: 'matematicas', label: 'Matemáticas', view: Matematicas, perGrade: false },
  { key: 'aprendizajes', label: 'Aprendizajes', view: Aprendizajes, perGrade: true },
  { key: 'calificaciones', label: 'Calificaciones', view: Calificaciones, perGrade: false },
  { key: 'asignaturas', label: 'Asignaturas', view: Asignaturas, perGrade: false },
  { key: 'comparar', label: 'Comparar con la tarjeta', view: Comparar, perGrade: false },
]

// Lo último que se eligió se vuelve a abrir, y las pestañas conservan el orden del maestro.
const remember = (key: string, value: string) => { try { localStorage.setItem(key, value) } catch { /* solo es una comodidad */ } }
const readTrimester = () => [0, 1, 2].find((t) => String(t) === localStorage.getItem('panel-evaluation-trimester')) ?? 0
const readTab = () => tabs.find((t) => t.key === localStorage.getItem('panel-evaluation-tab'))?.key ?? 'lecturas'
function readOrder() {
  const saved = (localStorage.getItem('panel-evaluation-tab-order') ?? '').split(',')
  const known = saved.filter((key) => tabs.some((t) => t.key === key))
  return [...known, ...tabs.map((t) => t.key).filter((key) => !known.includes(key))]
}

export function EvaluationPage() {
  const data = useEvaluation()
  const [tabKey, setTabKey] = useState(readTab)
  const [inactive, setInactive] = useState<number[]>([])
  const [trimester, setTrimester] = useState(readTrimester)
  const [order, setOrder] = useState(readOrder)
  const [dragged, setDragged] = useState('')
  const [editing, setEditing] = useState<string | null>(null)
  const [error, setError] = useState('')
  const [restored, setRestored] = useState(0)
  const header = <PageHeader eyebrow="GESTIÓN" title="Evaluación" description="Lecturas, dictados, matemáticas y calificaciones por trimestre." />
  const restore = <RestoreCopy onRestored={() => { setRestored((n) => n + 1); setEditing(null) }} />
  if (!data) return <>{header}<Card><EmptyState title="Todavía no hay datos de evaluación" description="Falta el archivo local de la escuela (src/data/escuela.local.json). Sin él no hay alumnos que mostrar." />{restore}</Card></>

  const tab = tabs.find((t) => t.key === tabKey)!
  const View = tab.view
  const grades = [...new Set(data.students.map((s) => s.grade))].sort()
  const active = grades.filter((g) => !inactive.includes(g))
  // Siempre queda al menos un grado activo.
  const toggleGrade = (grade: number) => setInactive((list) => list.includes(grade) ? list.filter((g) => g !== grade) : active.length > 1 ? [...list, grade] : list)
  const studentsOf = (list: number[]) => data.students.filter((s) => list.includes(s.grade))
  const save = (action: () => void) => {
    try { action(); setError(''); return true }
    catch { setError('No se pudo guardar el cambio en este navegador. El valor anterior se conservó.'); return false }
  }
  const today = new Date().toISOString().slice(0, 10)

  /** Coloca la pestaña `key` en el lugar que ocupa `target`. */
  const moveTab = (key: string, target: string) => {
    if (!key || key === target) return
    const next = order.filter((k) => k !== key)
    next.splice(order.indexOf(target), 0, key)
    setOrder(next)
    remember('panel-evaluation-tab-order', next.join())
  }
  const ordered = order.map((key) => tabs.find((t) => t.key === key)!)
  const addable = ['lecturas', 'velocidad', 'dictados'].includes(tab.key)

  return <>
    <h1 className="eval-hidden">Evaluación</h1>
    <div className="eval-top card" data-trimester={trimester + 1}>
      <div className="eval-bar">
        <div className="eval-trimesters" role="group" aria-label="Trimestre">
          {[0, 1, 2].map((t) => <button key={t} type="button" aria-pressed={t === trimester} data-trimester={t + 1} onClick={() => { setTrimester(t); remember('panel-evaluation-trimester', String(t)); setEditing(null) }}>{t + 1}.º trimestre</button>)}
        </div>
        <div className="eval-segment" role="group" aria-label="Grados activos">
          {grades.map((g) => <button key={g} type="button" aria-pressed={active.includes(g)} onClick={() => toggleGrade(g)}>{g}.º grado</button>)}
        </div>
        <div className="eval-downloads">
          <Button onClick={() => download(`evaluacion-${today}.json`, data)} title="Descarga una copia de todos los datos de evaluación"><Download size={15} />Descargar copia</Button>
          {restore}
          <Button onClick={() => download(`terminal-${today}.json`, { archivos: { ...terminalFiles(data), ...eventFiles(data) } })} title="Archivos para la terminal"><Download size={15} />Para la terminal</Button>
        </div>
      </div>
      <div className="eval-bar eval-bar-tabs">
        <div className="eval-tabs" role="tablist" aria-label="Secciones de evaluación">
          {ordered.map((t, i) => <button key={t.key} type="button" role="tab" draggable title="Arrastra para cambiar el orden (o Ctrl + flechas)"
            onDragStart={(event) => { event.dataTransfer?.setData('text/plain', t.key); setDragged(t.key) }} onDragOver={(event) => event.preventDefault()}
            onDrop={(event) => { event.preventDefault(); moveTab(dragged, t.key); setDragged('') }} onDragEnd={() => setDragged('')}
            onKeyDown={(event) => {
              const step = event.key === 'ArrowLeft' ? -1 : event.key === 'ArrowRight' ? 1 : 0
              if (!event.ctrlKey || !step || !ordered[i + step]) return
              event.preventDefault()
              moveTab(t.key, ordered[i + step].key)
            }} id={`eval-tab-${t.key}`} aria-controls="eval-panel" aria-selected={t.key === tabKey} onClick={() => { setTabKey(t.key); remember('panel-evaluation-tab', t.key); setEditing(null) }}>{t.label}</button>)}
        </div>
        {addable && <AddColumn key={`add-${tab.key}-${trimester}`} kind={tab.key as AddKind} data={data} trimester={trimester} save={save} editing={editing} onClose={() => setEditing(null)} />}
      </div>
    </div>
    {error && <p className="eval-error" role="alert">{error}</p>}
    <div key={restored} id="eval-panel" role="tabpanel" aria-labelledby={`eval-tab-${tab.key}`}>
      {tab.key === 'matematicas' && <p className="eval-note">Matemáticas se lleva por fechas del ciclo; no cambia con el trimestre.</p>}
      {!tab.perGrade ? <View key={`${tab.key}-${trimester}`} data={data} grade={active[0]} trimester={trimester} students={studentsOf(active)} grades={active} save={save} onEdit={setEditing} />
        : active.map((grade) => <section key={`${tab.key}-${grade}-${trimester}`} aria-label={`${grade}.º grado`}>
          {active.length > 1 && <h2 className="eval-subtitle">{grade}.º grado</h2>}
          <View data={data} grade={grade} trimester={trimester} students={studentsOf([grade])} grades={[grade]} save={save} onEdit={setEditing} />
        </section>)}
    </div>
    <p className="eval-note eval-foot">Los cambios se guardan en este navegador. A la terminal solo pasan velocidad, dictados y lecturas, desde «Comparar con la tarjeta». Cambios anotados: {data.events.length}.</p>
  </>
}
