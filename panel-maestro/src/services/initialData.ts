import type { ActivityClaim, ActivitySession, MovementRecord, Student, StudentAccount } from '../models/domain'
import { schoolSeed } from '../evaluation/store'
import { demoAccounts, demoActivities, demoClaims, demoMovements, demoStudents } from './testFixtures'

type InitialData = { students: readonly Student[]; accounts: readonly StudentAccount[]; activities: readonly ActivitySession[]; movements: readonly MovementRecord[]; claims: readonly ActivityClaim[] }

/** El nombre viene como «Apellido Apellido Nombres»: se muestra el primer nombre de pila. */
function preferredName(name: string) {
  const words = name.trim().split(/\s+/)
  const given = words[words.length > 2 ? 2 : words.length - 1] ?? ''
  return given.charAt(0) + given.slice(1).toLocaleLowerCase('es-MX')
}

function schoolData(): InitialData {
  const students: Student[] = (schoolSeed?.students ?? []).map((student) => ({ student_id: student.id, nfc_uid: null, name: student.name, preferred_name: preferredName(student.name), grade: student.grade, group: '', roster_number: student.id, avatar_asset: null, level: null, status: 'ACTIVE' }))
  // Cada alumno empieza con su cuenta en cero para poder registrar Áureos. No se inventan movimientos.
  return { students, accounts: students.map(({ student_id }) => ({ student_id, balance: 0, schema_version: 1 })), activities: [], movements: [], claims: [] }
}

export const initialData: InitialData = import.meta.env.MODE === 'test'
  ? { students: demoStudents, accounts: demoAccounts, activities: demoActivities, movements: demoMovements, claims: demoClaims }
  : schoolData()
