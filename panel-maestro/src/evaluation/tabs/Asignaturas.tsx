import { useState, type ChangeEvent, type FormEvent, type ReactNode } from 'react'
import { Download, Plus, Upload } from 'lucide-react'
import { Button, Card, EmptyState } from '../../components/ui'
import { bytes, catalogFiles, colors, emptyCatalog, FIELD_BYTES, icons, kinds, MAX_FIELDS, MAX_RUBRICS, MAX_SUBJECTS, NAME_BYTES, onColor, percentSum, readCatalog } from '../catalog'
import { importCatalog, removeSubject, saveSubject } from '../edits'
import type { Catalog, Rubric, Subject } from '../types'
import type { TabProps } from './shared'

const images = import.meta.glob<string>('../../assets/asig/*.png', { eager: true, import: 'default', query: '?url' })
const iconUrl = (key: string) => images[`../../assets/asig/asig_${String(icons.indexOf(key) + 1).padStart(2, '0')}_${key}.png`]

/** `rubric` null: rubro nuevo; `subject` null: asignatura nueva. */
type Target = { type: 'subject'; subject: Subject | null } | { type: 'rubric'; subject: Subject; index: number | null }

function downloadFiles(catalog: Catalog) {
  for (const [name, content] of Object.entries(catalogFiles(catalog))) {
    const url = URL.createObjectURL(new Blob([JSON.stringify(content)], { type: 'application/json' }))
    const link = document.createElement('a')
    link.href = url
    link.download = name
    link.click()
    URL.revokeObjectURL(url)
  }
}

export function Asignaturas({ data, trimester, save }: TabProps) {
  const catalog = data.catalog ?? emptyCatalog()
  const [target, setTarget] = useState<Target | null>(null)
  const [incoming, setIncoming] = useState<{ catalog: Catalog; skipped: number[] } | null>(null)
  const [message, setMessage] = useState('')
  const knownFields = [...new Set(catalog.subjects.flatMap((s) => s.fields))]

  const apply = (read: { catalog: Catalog; skipped: number[] }) => {
    if (!save(() => importCatalog(read.catalog))) return
    setIncoming(null)
    setMessage(`Se cargaron ${read.catalog.subjects.length} asignaturas de la tarjeta.${read.skipped.length ? ` No se pudieron leer: ${read.skipped.map((id) => `asig_${id}.json`).join(', ')}.` : ''}`)
  }
  const load = async (event: ChangeEvent<HTMLInputElement>) => {
    const input = event.target
    const chosen = [...(input.files ?? [])]
    input.value = ''
    try {
      const read = readCatalog(Object.fromEntries(await Promise.all(chosen.map(async (file) => [file.name, await file.text()] as const))))
      if (catalog.subjects.length) setIncoming(read)
      else apply(read)
    } catch (error) { setMessage(error instanceof Error ? error.message : 'No se pudieron leer los archivos.') }
  }

  return <>
    <div className="subjects-bar">
      <Button variant="primary" onClick={() => setTarget({ type: 'subject', subject: null })} disabled={catalog.subjects.length >= MAX_SUBJECTS}><Plus size={15} />Nueva asignatura</Button>
      <label className="button button-secondary"><Upload size={15} />Cargar de la terminal<input className="eval-hidden" type="file" accept=".json" multiple onChange={load} /></label>
      <Button onClick={() => downloadFiles(catalog)} disabled={!catalog.subjects.length}><Download size={15} />Descargar para la terminal</Button>
      <p>Van en la carpeta <b>banco_escolar/evaluacion</b> de la microSD. Carga primero los de la terminal: al copiarlos de regreso, su lista se reemplaza por esta.</p>
    </div>
    {message && <p className="eval-note" role="status">{message}</p>}
    {incoming && <div className="eval-error" role="alert">Se reemplazarán las {catalog.subjects.length} asignaturas del Panel por las {incoming.catalog.subjects.length} de la tarjeta. <Button onClick={() => apply(incoming)}>Sí, reemplazar</Button> <Button onClick={() => setIncoming(null)}>Cancelar</Button></div>}
    {!catalog.subjects.length ? <Card><EmptyState title="Todavía no hay asignaturas" description="Cárgalas de la microSD de la terminal o crea la primera." /></Card>
      : <div className="subjects-grid">{catalog.subjects.map((s) => {
        const rubrics = s.trimesters[trimester]
        const sum = percentSum(rubrics)
        return <section key={s.id} className="subject card" aria-label={s.name}>
          <header>
            <Badge subject={s} />
            <h3>{s.name}<small>{s.fields.join(' · ') || 'Sin campo asignado'}</small></h3>
            <Button onClick={() => setTarget({ type: 'subject', subject: s })} aria-label={`Editar asignatura ${s.name}`}>Editar</Button>
          </header>
          <div className="subject-total" aria-hidden="true">{rubrics.map((r, i) => <span key={i} style={{ width: `${r.percent}%`, background: colors[r.color][1] }} />)}</div>
          <ul>{rubrics.map((r, i) => <li key={i}><button type="button" onClick={() => setTarget({ type: 'rubric', subject: s, index: i })} aria-label={`Editar rubro ${r.name} de ${s.name}`}>
            <span className="subject-dot" style={{ background: colors[r.color][1] }} /><span>{r.name}{r.kind && <small>Vinculado a {kinds[r.kind]}</small>}</span><b>{r.percent} %</b>
          </button></li>)}</ul>
          <div className="subject-sum">
            <span className={sum === 100 ? 'eval-sum' : 'eval-sum eval-sum-off'}>Suma {sum} %</span>
            <Button onClick={() => setTarget({ type: 'rubric', subject: s, index: null })} disabled={rubrics.length >= MAX_RUBRICS}><Plus size={15} />Rubro</Button>
          </div>
        </section>
      })}</div>}
    {target?.type === 'subject' && <SubjectDialog subject={target.subject} known={knownFields} save={save} onClose={() => setTarget(null)} />}
    {target?.type === 'rubric' && <RubricForm subject={target.subject} index={target.index} trimester={trimester} save={save} onClose={() => setTarget(null)} />}
  </>
}

function Badge({ subject }: { subject: Subject }) {
  return <span className="subject-badge" style={{ background: colors[subject.color][1], color: onColor(subject.color) }} aria-hidden="true">
    {subject.icon ? <img src={iconUrl(subject.icon)} alt="" style={subject.color === 3 ? { filter: 'brightness(.2)' } : undefined} /> : subject.name.slice(0, 1).toUpperCase()}
  </span>
}

type DialogProps = { heading: string; context: string; problem: string; warning: string; canRemove: boolean; onSubmit: () => void; onRemove: () => void; onClose: () => void; children: ReactNode }

function Dialog({ heading, context, problem, warning, canRemove, onSubmit, onRemove, onClose, children }: DialogProps) {
  const [removing, setRemoving] = useState(false)
  const submit = (event: FormEvent) => { event.preventDefault(); onSubmit() }
  return <div className="eval-overlay" onKeyDown={(event) => { if (event.key === 'Escape') onClose() }}>
    <form className="eval-dialog eval-dialog-wide card" onSubmit={submit} noValidate role="dialog" aria-modal="true" aria-label={heading}>
      <header><h2>{heading}</h2><p>{context}</p></header>
      {children}
      {problem && <p className="eval-error" role="alert">{problem}</p>}
      {removing && <div className="eval-error" role="alert">{warning} <Button type="button" onClick={onRemove}>Sí, eliminar</Button></div>}
      <footer>
        {canRemove && !removing && <Button type="button" className="eval-remove" onClick={() => setRemoving(true)}>Eliminar</Button>}
        <Button type="button" onClick={onClose}>Cancelar</Button>
        <Button variant="primary" type="submit">Guardar</Button>
      </footer>
    </form>
  </div>
}

function ColorChoice({ value, onChange }: { value: number; onChange: (color: number) => void }) {
  return <fieldset className="eval-block"><legend>Color</legend><div className="subject-choices">
    {colors.map(([name, hex], i) => <label key={name} title={name}><input type="radio" name="color" aria-label={name} checked={value === i} onChange={() => onChange(i)} /><span className="swatch" style={{ background: hex }} /></label>)}
  </div></fieldset>
}

const nameProblem = (name: string) => (!name ? 'Escribe el nombre.' : bytes(name) > NAME_BYTES ? 'El nombre es muy largo para la terminal.' : '')

function SubjectDialog({ subject, known, save, onClose }: { subject: Subject | null; known: string[]; save: TabProps['save']; onClose: () => void }) {
  const [name, setName] = useState(subject?.name ?? '')
  const [color, setColor] = useState(subject?.color ?? 0)
  const [icon, setIcon] = useState(subject?.icon ?? '')
  const [fields, setFields] = useState(subject?.fields ?? [])
  const [extra, setExtra] = useState<string[]>([])
  const [field, setField] = useState('')
  const [problem, setProblem] = useState('')
  const options = [...new Set([...known, ...extra])]

  const toggle = (value: string) => {
    if (fields.includes(value)) return setFields(fields.filter((f) => f !== value))
    if (fields.length >= MAX_FIELDS) return setProblem(`Máximo ${MAX_FIELDS} campos formativos por asignatura.`)
    setFields([...fields, value])
  }
  const addField = () => {
    const value = field.trim()
    if (!value) return
    if (bytes(value) > FIELD_BYTES) return setProblem('El campo formativo es muy largo para la terminal.')
    const same = options.find((o) => o.toLowerCase() === value.toLowerCase())
    if (!same) setExtra([...extra, value])
    if (!fields.includes(same ?? value)) toggle(same ?? value)
    setField('')
  }
  const submit = () => {
    const issue = nameProblem(name.trim())
    if (issue) return setProblem(issue)
    if (save(() => saveSubject({ id: subject?.id ?? 0, name: name.trim(), color, icon, fields, trimesters: subject?.trimesters ?? [[], [], []] }))) onClose()
  }

  return <Dialog heading={subject ? 'Editar asignatura' : 'Nueva asignatura'} context="Vale para todo el ciclo; los rubros cambian por trimestre." problem={problem}
    warning="Se quitará la asignatura con los rubros de los tres trimestres." canRemove={!!subject} onSubmit={submit} onClose={onClose}
    onRemove={() => { if (save(() => removeSubject(subject!.id))) onClose() }}>
    <label className="eval-select">Nombre<input className="eval-title" autoFocus value={name} onChange={(event) => setName(event.target.value)} /></label>
    <ColorChoice value={color} onChange={setColor} />
    <fieldset className="eval-block"><legend>Icono</legend><div className="subject-choices">
      {['', ...icons].map((key) => <label key={key} title={key.replace('_', ' ') || 'Sin icono'}><input type="radio" name="icon" aria-label={key.replace('_', ' ') || 'Sin icono'} checked={icon === key} onChange={() => setIcon(key)} />
        <span className="icon">{key ? <img src={iconUrl(key)} alt="" /> : '—'}</span></label>)}
    </div></fieldset>
    <fieldset className="eval-block"><legend>Campos formativos</legend>
      {options.map((o) => <label key={o} className="eval-check"><input type="checkbox" checked={fields.includes(o)} onChange={() => toggle(o)} />{o}</label>)}
      <div className="eval-unit subject-new"><input className="eval-title" aria-label="Nuevo campo formativo" placeholder="Nuevo campo formativo" value={field} onChange={(event) => setField(event.target.value)}
        onKeyDown={(event) => { if (event.key === 'Enter') { event.preventDefault(); addField() } }} /><Button type="button" onClick={addField}>Agregar</Button></div>
    </fieldset>
  </Dialog>
}

function RubricForm({ subject, index, trimester, save, onClose }: { subject: Subject; index: number | null; trimester: number; save: TabProps['save']; onClose: () => void }) {
  const list = subject.trimesters[trimester]
  const rubric = index === null ? undefined : list[index]
  const others = list.filter((_, i) => i !== index)
  const left = Math.max(0, 100 - percentSum(others))
  const [name, setName] = useState(rubric?.name ?? '')
  const [percent, setPercent] = useState(String(rubric?.percent ?? left))
  const [color, setColor] = useState(rubric?.color ?? list.length % colors.length)
  const [kind, setKind] = useState(rubric?.kind ?? '')
  const [problem, setProblem] = useState('')

  const store = (next: Rubric[]) => {
    if (save(() => saveSubject({ ...subject, trimesters: subject.trimesters.map((r, t) => (t === trimester ? next : r)) }))) onClose()
  }
  // Como en la terminal: elegir un vínculo llena el nombre si estaba vacío o era el del vínculo anterior.
  const link = (value: string) => {
    if (!name.trim() || name === kinds[kind]) setName(value ? kinds[value] : '')
    setKind(value)
  }
  const submit = () => {
    const issue = nameProblem(name.trim())
    if (issue) return setProblem(issue)
    const value = Number(percent)
    if (!percent.trim() || !Number.isInteger(value) || value < 0 || value > left) return setProblem(`El porcentaje va de 0 a ${left}, sin decimales.`)
    const saved = { name: name.trim(), percent: value, color, kind }
    store(index === null ? [...list, saved] : list.map((r, i) => (i === index ? saved : r)))
  }

  return <Dialog heading={rubric ? 'Editar rubro' : 'Nuevo rubro'} context={`${trimester + 1}.º trimestre · ${subject.name} · Disponible: ${left} %`} problem={problem}
    warning="Se quitará el rubro de este trimestre." canRemove={!!rubric} onSubmit={submit} onRemove={() => store(others)} onClose={onClose}>
    <div className="eval-dialog-fields">
      <label className="eval-select eval-wide">Nombre<input className="eval-title" autoFocus value={name} onChange={(event) => setName(event.target.value)} /></label>
      <label className="eval-select">Porcentaje<input className="eval-title" inputMode="numeric" value={percent} onChange={(event) => setPercent(event.target.value)} /></label>
      <label className="eval-select">Vinculado a<select value={kind} onChange={(event) => link(event.target.value)}>
        {Object.entries(kinds).map(([key, label]) => <option key={key} value={key} disabled={!!key && others.some((r) => r.kind === key)}>{label}</option>)}
      </select></label>
    </div>
    <ColorChoice value={color} onChange={setColor} />
  </Dialog>
}
