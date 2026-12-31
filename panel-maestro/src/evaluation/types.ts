/** Datos de evaluación capturados por el maestro. Las llaves de alumno son su número (`student_id`) como texto. */
export type Grade = '3' | '4'
export type PerGrade<T> = Record<Grade, T>
export type Values = Record<string, number | null>

export interface EvaluationStudent { id: number; grade: number; name: string }

export type Source =
  | { type: 'dictation' }
  | { type: 'comprehension' }
  | { type: 'speed'; mode: 'T1' | 'T2' | 'T3' }
  | { type: 'literacy3' }
  /** `scale` es 'M' (ajustar al mejor del grado) o el máximo de puntos. Sin `scale` el promedio ya es 0-10. */
  | { type: 'learning'; group: string; scale?: PerGrade<number | 'M'> }
  | { type: 'input'; col: string; label: string; cap: boolean; max?: PerGrade<number>; scale?: PerGrade<number | 'M'> }
  | { type: 'average'; parts: Extract<Source, { type: 'input' }>[] }

export interface GradePart { label: string; source: Source; weight: PerGrade<number>; max: PerGrade<number | null> }
export interface GradeField { key: string; title: string; parts: GradePart[] }

export interface TrimesterGrades {
  fields: GradeField[]
  /** inputs[alumno][columna] */
  inputs: Record<string, Values>
  /** Puntos extra: extra[alumno][campo] */
  extra: Record<string, Values>
  enrolled: string[]
}

export interface LearningGroup {
  key: string
  title: string
  items: PerGrade<{ key: string; label: string }[]>
  values: Record<string, Values>
}

/** Asignaturas y rubros con la misma forma que `banco_escolar/evaluacion/` de la terminal. */
export interface Rubric { name: string; percent: number; color: number; /** '' = sin vínculo */ kind: string }
export interface Subject { id: number; name: string; color: number; /** '' = sin icono */ icon: string; fields: string[]; /** Rubros de cada trimestre (3) */ trimesters: Rubric[][] }
export interface Catalog { next: number; subjects: Subject[]; /** Ids del índice cuyo archivo no se pudo leer */ unread?: number[] }

export interface ChangeEvent {
  v: 1
  op: string
  dev: string
  sid: number
  /** READING, DICTATION y COMPREHENSION los comparte la terminal; el resto solo existe en el Panel. */
  kind: 'READING' | 'DICTATION' | 'COMPREHENSION' | 'LEARNING' | 'GRADE_INPUT' | 'EXTRA' | 'MATH' | 'READING_TITLE' | 'CALENDAR' | 'RUBRIC' | 'SUBJECT'
  date: string | null
  item: string | null
  d: Record<string, unknown>
  at: number
  origin: 'PANEL' | 'TERMINAL'
  ver: number
  base: number
}

export interface EvaluationData {
  version: 1
  cycle: string
  /** Registro de cambios hechos en el Panel (ver docs/INTERCAMBIO_DATOS_ACADEMICOS.md). */
  events: ChangeEvent[]
  students: EvaluationStudent[]
  /** scores[alumno][trimestre 0-2][lectura] = [literal, inferencial, crítica], 0 a 3 */
  comprehension: { readings: number[]; scores: Record<string, (number | null)[][][]>; titles?: Record<string, string> }
  /** levels[grado] = [mínimo "cerca del estándar" - 0, ...]: [RA, CE, E] como en el Excel */
  speed: { dates: { key: string; trimester: number; month: string; label: string; x: number; date: string }[]; values: Record<string, Values>; levels: PerGrade<number[]> }
  /** errors[alumno][fecha]; levels[grado] = [límite RA, límite CE] como fracción de errores */
  dictation: { dates: { key: string; trimester: number; label: string; words: number; date: string }[]; errors: Record<string, Values>; levels: PerGrade<number[]> }
  math: {
    progress: { columns: { key: string; label: string }[]; values: Record<string, Values> }
    operations: { columns: { key: string; label: string }[]; values: Record<string, Values> }
    tables: { values: Record<string, Values> }
  }
  /** Índice 0 = 1.er trimestre */
  learning: LearningGroup[][]
  grades: TrimesterGrades[]
  catalog?: Catalog
}
