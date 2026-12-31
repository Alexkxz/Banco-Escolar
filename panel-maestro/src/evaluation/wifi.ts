/** Sincronización por Wi-Fi con la pantalla «Sincronizar» de la terminal (`src/network/panel_sync.cpp`). */
import { parseCard, type Card } from './compare'

export interface Connection { address: string; code: string; rev: string }

/** Acepta «192.168.1.50», con o sin http://, y nada más. */
export function baseUrl(address: string) {
  const host = address.trim().replace(/^https?:\/\//i, '').replace(/\/+$/, '')
  if (!/^[a-z0-9.-]+(:\d+)?$/i.test(host)) throw new Error('Escribe la dirección que muestra la terminal, por ejemplo 192.168.1.50.')
  return `http://${host}`
}

async function request(connection: Pick<Connection, 'address' | 'code'>, path: string, query = '', body?: string) {
  const url = `${baseUrl(connection.address)}/api/sync/${path}?code=${encodeURIComponent(connection.code.replace(/\D/g, ''))}${query}`
  let response: Response
  try {
    // Texto plano: así el navegador no hace una consulta previa que la terminal no contesta.
    response = await fetch(url, { method: body === undefined ? 'GET' : 'POST', body, headers: body === undefined ? undefined : { 'Content-Type': 'text/plain' }, signal: AbortSignal.timeout(30000) })
  } catch {
    throw new Error('No se pudo conectar. Revisa que la terminal tenga abierta la pantalla Sincronizar y que esté en la misma red Wi-Fi.')
  }
  if (!response.ok) {
    const detail = await response.json().then((d: { error?: string }) => d.error).catch(() => undefined)
    throw new Error(detail ? `La terminal respondió: ${detail}.` : `La terminal respondió con el error ${response.status}.`)
  }
  return response
}

export async function fetchTerminal(address: string, code: string): Promise<{ card: Card; photoIds: number[]; connection: Connection }> {
  const data = await (await request({ address, code }, 'data')).json() as { rev: string; files: Record<string, unknown>; photos: number[] }
  const card = parseCard(Object.fromEntries(Object.entries(data.files).map(([name, content]) => [name, JSON.stringify(content)])))
  return { card, photoIds: data.photos, connection: { address, code, rev: data.rev } }
}

export const fetchPhoto = async (connection: Connection, id: number) => (await request(connection, 'photo', `&id=${id}`)).blob()

export async function sendFiles(connection: Connection, files: Record<string, unknown>) {
  await request(connection, 'apply', `&rev=${connection.rev}`, JSON.stringify({ files }))
}

export async function sendPhoto(connection: Connection, id: number, bytes: Uint8Array) {
  await request(connection, 'photo', `&id=${id}`, btoa(Array.from(bytes, (b) => String.fromCharCode(b)).join('')))
}
