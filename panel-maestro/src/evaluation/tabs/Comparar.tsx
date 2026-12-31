import { useEffect, useState, type ChangeEvent, type FormEvent } from 'react'
import { CircleCheck, Download, Upload, Wifi } from 'lucide-react'
import { Button, Card as Box } from '../../components/ui'
import { loadPersistedStudentImages } from '../../services/demoPanelService'
import { useStudentPhotos } from '../../students/StudentPhotoContext'
import { cardBase, compare, defaultChoice, matchStudents, parseCard, updateCard, type Card, type Choice, type Difference, type Value } from '../compare'
import { applyFromCard, mergeFromCard } from '../edits'
import { getEvaluation } from '../store'
import { readKnown, rememberKnown } from '../syncBase'
import { fetchPhoto, fetchTerminal, sendFiles, sendPhoto, type Connection } from '../wifi'
import { zip } from '../zip'
import type { TabProps } from './shared'

/** Lo que la terminal puede mostrar: JPEG de hasta 256 px y 64 KB. */
const PHOTO_SIDE = 120

/** Sin `connection` los datos vienen de la carpeta de la microSD. */
type Loaded = { card: Card; photos: Map<number, () => Promise<Blob>>; connection?: Connection }
const ADDRESS_KEY = 'panel-terminal-address'

const names: Record<Difference['kind'], string> = { speed: 'Velocidad', dictation: 'Dictado (errores)', words: 'Dictado (palabras)', reading: 'Comprensión (L, I, C)' }
const show = (value: Value) => (value === null ? '—' : Array.isArray(value) ? value.map((v) => v ?? '—').join(', ') : String(value))
const day = (d: Difference) => (d.kind === 'reading' ? `Lectura ${d.nth}` : new Date(`${d.date}T00:00:00`).toLocaleDateString('es-MX', { day: 'numeric', month: 'short', year: 'numeric' }))

async function terminalPhoto(blob: Blob): Promise<Uint8Array> {
  const image = await createImageBitmap(blob)
  const canvas = document.createElement('canvas')
  canvas.width = canvas.height = PHOTO_SIDE
  const side = Math.min(image.width, image.height)
  const context = canvas.getContext('2d')!
  context.fillStyle = '#fff'
  context.fillRect(0, 0, PHOTO_SIDE, PHOTO_SIDE)
  context.drawImage(image, (image.width - side) / 2, (image.height - side) / 2, side, side, 0, 0, PHOTO_SIDE, PHOTO_SIDE)
  image.close()
  const result = await new Promise<Blob | null>((resolve) => canvas.toBlob(resolve, 'image/jpeg', 0.85))
  if (!result) throw new Error('No se pudo preparar una foto.')
  return new Uint8Array(await result.arrayBuffer())
}

function download(name: string, blob: Blob) {
  const url = URL.createObjectURL(blob)
  const link = document.createElement('a')
  link.href = url
  link.download = name
  link.click()
  URL.revokeObjectURL(url)
}

export function Comparar({ data }: TabProps) {
  const photos = useStudentPhotos()
  const [loaded, setLoaded] = useState<Loaded | null>(null)
  const [choices, setChoices] = useState<Record<string, Choice>>({})
  const [message, setMessage] = useState('')
  const [done, setDone] = useState('')
  const [skipped, setSkipped] = useState<string[]>([])
  const [busy, setBusy] = useState(false)
  const [address, setAddress] = useState(() => localStorage.getItem(ADDRESS_KEY) ?? '')
  const [code, setCode] = useState('')

  const connect = async (event: FormEvent) => {
    event.preventDefault()
    setBusy(true); setMessage(''); setDone(''); setSkipped([]); setChoices({}); setLoaded(null)
    try {
      const { card, photoIds, connection } = await fetchTerminal(address, code)
      try { localStorage.setItem(ADDRESS_KEY, address) } catch { /* solo es una comodidad */ }
      setLoaded({ card, connection, photos: new Map(photoIds.map((id) => [id, () => fetchPhoto(connection, id)])) })
    } catch (error) {
      setMessage(error instanceof Error ? error.message : 'No se pudieron traer los datos.')
    } finally { setBusy(false) }
  }

  const load = async (event: ChangeEvent<HTMLInputElement>) => {
    const input = event.target
    const files = [...(input.files ?? [])]
    input.value = ''
    const path = (file: File) => file.webkitRelativePath || file.name
    setMessage(''); setDone(''); setSkipped([]); setChoices({})
    try {
      const base = cardBase(files.map(path))
      const inside = files.filter((f) => path(f).startsWith(base)).map((f) => [path(f).slice(base.length), f] as const)
      const texts = await Promise.all(inside.filter(([name]) => /^(manifiesto|alumnos)\.json$|^alumnos\/\d+\.json$|^respaldo\/pendiente\.json$/.test(name)).map(async ([name, f]) => [name, await f.text()] as const))
      const cardPhotos = new Map(inside.flatMap(([name, f]) => { const found = /^fotos\/(\d+)\.jpg$/.exec(name); return found ? [[Number(found[1]), () => Promise.resolve(new Blob([f], { type: 'image/jpeg' }))] as const] : [] }))
      setLoaded({ card: parseCard(Object.fromEntries(texts)), photos: cardPhotos })
    } catch (error) {
      setLoaded(null)
      setMessage(error instanceof Error ? error.message : 'No se pudo leer la carpeta.')
    }
  }

  const match = loaded && matchStudents(data, loaded.card)
  const compared = loaded ? compare(data, loaded.card, readKnown()) : null
  const list = compared?.list ?? []
  // Se anota lo que ya coincide, para reconocer después un borrado.
  useEffect(() => { if (compared) rememberKnown(compared.same, compared.gone) }, [loaded, data])
  const choiceOf = (d: Difference) => choices[d.key] ?? defaultChoice(d)
  const toPanelPhotos = loaded && match ? match.pairs.filter((p) => loaded.photos.has(p.card.id) && !photos.photos.has(p.panel.id)) : []
  const toCardPhotos = loaded && match ? match.pairs.filter((p) => !loaded.photos.has(p.card.id) && photos.photos.has(p.panel.id)) : []
  const pending = list.filter((d) => choiceOf(d) === 'skip').length

  const apply = async () => {
    if (!loaded) return
    setBusy(true)
    try {
      const fromCard = list.filter((d) => choiceOf(d) === 'card')
      const fromPanel = list.filter((d) => choiceOf(d) === 'panel')
      // Primero se prepara y se envía lo de la terminal; el Panel solo cambia si eso salió bien.
      const stored = toCardPhotos.length ? await loadPersistedStudentImages() : []
      // Cada foto va por separado: una dañada se avisa, pero no detiene los datos ni las demás.
      let failed = 0
      const newPhotos: [number, Uint8Array][] = []
      for (const pair of toCardPhotos) {
        const image = stored.find((i) => i.student_id === pair.panel.id)
        try { if (image?.blob instanceof Blob) newPhotos.push([pair.card.id, await terminalPhoto(image.blob)]) }
        catch { failed++ }
      }
      const panelPhotos: [number, Blob][] = []
      for (const pair of toPanelPhotos) {
        try { panelPhotos.push([pair.panel.id, new Blob([await (await loaded.photos.get(pair.card.id)!()).arrayBuffer()], { type: 'image/jpeg' })]) }
        catch { failed++ }
      }
      // La tarjeta recibe también lo que el Panel toma de ella, para calcular la calificación de dictado.
      const draft = structuredClone(getEvaluation()!)
      mergeFromCard(draft, fromCard, loaded.card)
      const result = updateCard(loaded.card, fromPanel, draft)
      const names = Object.keys(result.files)
      let sent = 'La terminal no necesita cambios.'
      let sentPhotos = 0
      if (loaded.connection) {
        if (names.length) await sendFiles(loaded.connection, result.files)
        for (const [id, bytes] of newPhotos) {
          try { await sendPhoto(loaded.connection, id, bytes); sentPhotos++ }
          catch { failed++ }
        }
        if (names.length || sentPhotos) sent = `La terminal recibió ${names.length} archivos y ${sentPhotos} fotos.`
      } else {
        const output = Object.fromEntries([
          ...names.map((name) => [`banco_escolar/${name}`, new TextEncoder().encode(JSON.stringify(result.files[name]))] as const),
          ...newPhotos.map(([id, bytes]) => [`banco_escolar/fotos/${id}.jpg`, bytes] as const),
        ])
        const count = Object.keys(output).length
        if (count) { download('tarjeta-corregida.zip', zip(output)); sent = `Se descargó tarjeta-corregida.zip con ${count} archivos para la tarjeta.` }
      }
      if (fromCard.length) applyFromCard(fromCard, loaded.card)
      const done = [...fromCard.map((d) => [d.key, d.card] as const), ...(result.skipped.length ? [] : fromPanel.map((d) => [d.key, d.panel] as const))]
      rememberKnown(done.filter(([, value]) => value !== null).map(([key]) => key), done.filter(([, value]) => value === null).map(([key]) => key))
      let copied = 0
      for (const [id, blob] of panelPhotos) {
        try {
          const image = await createImageBitmap(blob)
          await photos.setPhoto(id, blob, `alumno-${id}.jpg`, { width: image.width, height: image.height })
          image.close()
          copied++
        } catch { failed++ }
      }
      setSkipped(result.skipped)
      setDone(`Listo. Panel: ${fromCard.length} datos y ${copied} fotos copiados. ${sent}${failed ? ` No se pudieron copiar ${failed} fotos; los datos sí.` : ''}`)
      // Lo comparado ya no vale: para revisar de nuevo se vuelve a cargar la carpeta.
      setLoaded(null)
    } catch (error) {
      setMessage(error instanceof Error ? error.message : 'No se pudo aplicar la comparación.')
    } finally { setBusy(false) }
  }

  return <>
    {done && <p className="eval-success" role="status" ref={(element) => element?.scrollIntoView?.({ block: 'nearest' })}><CircleCheck size={20} />{done}</p>}
    {message && <p className="eval-error" role="alert">{message}</p>}
    <Box className="compare-card">
      <h3>Conectar por Wi-Fi</h3>
      <p>En la terminal entra a <b>Configuración › Sincronizar</b> (desliza a la segunda página) y escribe aquí lo que muestra. Traer los datos no modifica nada.</p>
      <form className="compare-connect" onSubmit={connect}>
        <label className="eval-select">Dirección<input className="eval-title" value={address} placeholder="192.168.1.50" onChange={(event) => setAddress(event.target.value)} /></label>
        <label className="eval-select">Código<input className="eval-title" value={code} inputMode="numeric" autoComplete="off" placeholder="123 456" onChange={(event) => setCode(event.target.value)} /></label>
        <Button variant="primary" type="submit" disabled={busy || !address.trim() || code.replace(/\D/g, '').length !== 6}><Wifi size={15} />Traer datos</Button>
      </form>
    </Box>
    <Box className="compare-card">
      <h3>Sin Wi-Fi: con la microSD</h3>
      <p>Saca la microSD de la terminal (apagada), ponla en la computadora y elige la carpeta <b>banco_escolar</b>. Copia esa carpeta a tu PC antes de cambiarla. Elegirla no modifica nada.</p>
      <label className="button button-secondary"><Upload size={15} />Elegir carpeta banco_escolar<input className="eval-hidden" type="file" multiple onChange={load} {...{ webkitdirectory: '' }} /></label>
    </Box>
    {!!skipped.length && <div className="eval-error" role="alert">No se copiaron a la tarjeta: {skipped.join('; ')}.</div>}
    {loaded && match && <Box className="compare-card">
      <p>{match.pairs.length} alumnos coinciden por nombre.
        {!!match.onlyCard.length && ` Solo en la terminal (no se tocan): ${match.onlyCard.join(', ')}.`}
        {!!match.onlyPanel.length && ` Solo en el Panel: ${match.onlyPanel.join(', ')}.`}</p>
      <p className="compare-photos">Fotos: {toPanelPhotos.length} se copiarán al Panel y {toCardPhotos.length} a la tarjeta.</p>
      {!list.length ? <p><b>Velocidad, dictados y lecturas coinciden.</b></p> : <table aria-label="Diferencias">
        <thead><tr><th>Trimestre</th><th>Dato</th><th>Alumno</th><th>Fecha o lectura</th><th>Panel</th><th>Terminal</th><th>Qué hacer</th></tr></thead>
        <tbody>{list.map((d) => <tr key={d.key} className={d.type === 'conflict' ? 'compare-conflict' : undefined}>
          <td>{d.trimester}.º</td><td>{names[d.kind]}</td><td>{d.name}</td><td>{day(d)}</td><td>{show(d.panel)}</td><td>{show(d.card)}</td>
          <td><select aria-label={`Qué hacer: ${names[d.kind]}, ${d.name}, ${day(d)}`} value={choiceOf(d)} onChange={(event) => setChoices({ ...choices, [d.key]: event.target.value as Choice })}>
            <option value="skip">No cambiar</option>
            {(d.type !== 'card') && <option value="panel">{d.deleted === 'panel' ? 'Borrar en la terminal' : d.deleted === 'card' ? 'Vale el Panel (recuperar)' : 'Vale el Panel'}</option>}
            {(d.type === 'card' || (d.type === 'conflict' && d.card !== null) || d.deleted === 'card') && <option value="card">{d.deleted === 'card' ? 'Borrar en el Panel' : d.deleted === 'panel' ? 'Vale la terminal (recuperar)' : 'Vale la terminal'}</option>}
          </select></td>
        </tr>)}</tbody>
      </table>}
      {list.some((d) => d.deleted) && <p>Hay datos borrados en un lado: quedan en «No cambiar» hasta que decidas.</p>}
      {!!pending && <p>Sin decidir: {pending}. Se quedan como están.</p>}
      <Button variant="primary" onClick={apply} disabled={busy || (list.length === pending && !toPanelPhotos.length && !toCardPhotos.length)}><Download size={15} />{loaded.connection ? 'Sincronizar' : 'Aplicar y descargar para la tarjeta'}</Button>
    </Box>}
  </>
}
