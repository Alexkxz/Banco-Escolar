import { useSyncExternalStore } from 'react'
import type { EvaluationData } from './types'

/** El archivo local no se versiona: contiene datos reales. Sin él, el panel abre vacío. */
const files = import.meta.glob<EvaluationData>('../data/*.local.json', { eager: true, import: 'default' })
export const schoolSeed: EvaluationData | null = Object.values(files)[0] ?? null

const KEY = 'panel-evaluation-v1'
const listeners = new Set<() => void>()

function read(): EvaluationData | null {
  try {
    const stored = localStorage.getItem(KEY)
    if (stored) return JSON.parse(stored) as EvaluationData
  } catch { /* almacenamiento no disponible o dañado: se usa el archivo local */ }
  return schoolSeed
}

let current = read()

export function getEvaluation() { return current }

/** Aplica un cambio sobre una copia y la guarda en este navegador. Lanza si no se pudo guardar. */
export function updateEvaluation(change: (draft: EvaluationData) => void) {
  if (!current) return
  // Otra pestaña pudo guardar algo: se parte de lo último guardado, no de lo que esta tenía.
  const draft = structuredClone(read() ?? current)
  change(draft)
  localStorage.setItem(KEY, JSON.stringify(draft))
  current = draft
  listeners.forEach((listener) => listener())
}

/** Cambia toda la evaluación por `data` (una copia restaurada). Lanza si no se pudo guardar. */
export function replaceEvaluation(data: EvaluationData) {
  localStorage.setItem(KEY, JSON.stringify(data))
  current = data
  listeners.forEach((listener) => listener())
}

// Lo que guarda otra pestaña se ve aquí de inmediato.
window.addEventListener('storage', (event) => {
  if (event.key !== KEY && event.key !== null) return
  current = read()
  listeners.forEach((listener) => listener())
})

export function useEvaluation() {
  return useSyncExternalStore((listener) => { listeners.add(listener); return () => listeners.delete(listener) }, getEvaluation)
}
