/** Los nombres vienen como «APELLIDO APELLIDO NOMBRE(S)». */
const particles = new Set(['de', 'del', 'la', 'las', 'los', 'y'])
const isParticle = (word: string) => particles.has(word.toLocaleLowerCase('es'))
const capitalize = (word: string) => word.charAt(0).toLocaleUpperCase('es') + word.slice(1).toLocaleLowerCase('es')
const pretty = (words: string[]) => words.map((w, i) => (i && isParticle(w) ? w.toLocaleLowerCase('es') : capitalize(w))).join(' ')

function split(full: string) {
  const words = full.trim().split(/\s+/)
  const surnames: string[][] = []
  let start = 0
  // Separa dos apellidos, contando las partículas como parte del apellido («De la Cruz»).
  while (surnames.length < 2 && start < words.length - 1) {
    const from = start
    while (start < words.length - 1 && isParticle(words[start])) start++
    if (start < words.length - 1) start++
    surnames.push(words.slice(from, start))
  }
  return { given: words.slice(start), surnames }
}

/** Cuánto del nombre se muestra: 1 primer nombre, 2 nombres, 3 con primer apellido, 4 completo. */
export type NameDetail = 1 | 2 | 3 | 4

/** Si dos alumnos quedarían iguales sin apellidos, se agrega la inicial. */
export function shortName(full: string, everyone: string[], detail: NameDetail = 2) {
  const shown = (name: string) => { const { given } = split(name); return pretty(detail === 1 ? given.slice(0, 1) : given) }
  const { surnames } = split(full)
  const base = shown(full)
  if (detail > 2) return [base, ...surnames.slice(0, detail - 2).map(pretty)].join(' ')
  const initial = surnames[0]?.find((w) => !isParticle(w))?.charAt(0).toLocaleUpperCase('es')
  return initial && everyone.some((other) => other !== full && shown(other) === base) ? `${base} ${initial}.` : base
}
