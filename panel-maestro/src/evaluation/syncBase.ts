/** Datos que alguna vez fueron iguales en el Panel y en la terminal. Si luego falta en un lado, se borró ahí. */
const KEY = 'panel-sync-known'

export function readKnown(): Set<string> {
  try { return new Set(JSON.parse(localStorage.getItem(KEY) ?? '[]') as string[]) }
  catch { return new Set() }
}

export function rememberKnown(add: string[], remove: string[] = []) {
  const known = readKnown()
  add.forEach((key) => known.add(key))
  remove.forEach((key) => known.delete(key))
  try { localStorage.setItem(KEY, JSON.stringify([...known])) } catch { /* sin espacio: solo se pierde la pista */ }
}
