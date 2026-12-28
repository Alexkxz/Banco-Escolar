import type { ActivityClaim, ActivitySession, MovementRecord, Student, StudentAccount } from '../models/domain'

/** Datos inventados que usan únicamente las pruebas automáticas. */
export const demoStudents: readonly Student[] = [
  { student_id: 201, nfc_uid: null, name: 'Ximena Sol', preferred_name: 'Ximena', grade: 3, group: 'A', roster_number: 1, avatar_asset: null, level: null, status: 'ACTIVE' },
  { student_id: 202, nfc_uid: null, name: 'Bruno Vega', preferred_name: 'Bruno', grade: 3, group: 'A', roster_number: 2, avatar_asset: null, level: null, status: 'ACTIVE' },
  { student_id: 203, nfc_uid: null, name: 'Lía Robles', preferred_name: 'Lía', grade: 3, group: 'A', roster_number: 3, avatar_asset: null, level: null, status: 'ACTIVE' },
  { student_id: 204, nfc_uid: null, name: 'Gael Luna', preferred_name: 'Gael', grade: 4, group: 'B', roster_number: 1, avatar_asset: null, level: null, status: 'INACTIVE' },
  { student_id: 205, nfc_uid: null, name: 'Mara Ríos', preferred_name: 'Mara', grade: 4, group: 'B', roster_number: 2, avatar_asset: null, level: null, status: 'ACTIVE' },
  { student_id: 206, nfc_uid: null, name: 'Teo Nube', preferred_name: 'Teo', grade: 4, group: 'B', roster_number: 3, avatar_asset: null, level: null, status: 'ACTIVE' },
]

// Saldo directo de cada cuenta demo; el Dashboard nunca lo reconstruye desde movimientos.
export const demoAccounts: readonly StudentAccount[] = [
  { student_id: 201, balance: 125, schema_version: 1 },
  // Saldo reducido para ilustrar una anulación cuyo inverso permite saldo negativo.
  { student_id: 202, balance: 10, schema_version: 1 },
  { student_id: 203, balance: 45, schema_version: 1 },
  { student_id: 204, balance: 45, schema_version: 1 },
  { student_id: 205, balance: 35, schema_version: 1 },
  // Teo (206) ilustra un alumno registrado sin cuenta y sin saldo asignado.
]

export const demoActivities: readonly ActivitySession[] = [
  { id: 8101, activity_number_enabled: true, activity_number: 1, reward_amount: 10, duration_seconds: 3600, participant_mode: 'ALL', participant_student_ids: [201, 202, 203, 204, 205, 206], started_at: Date.parse('2026-10-01T08:00:00Z') / 1000, status: 'ACTIVE', closed_at: 0 },
  { id: 8102, activity_number_enabled: true, activity_number: 2, reward_amount: 15, duration_seconds: 1800, participant_mode: 'SELECTED', participant_student_ids: [201, 202, 203], started_at: Date.parse('2026-10-06T12:30:00Z') / 1000, status: 'FINISHED', closed_at: Date.parse('2026-10-06T14:30:00Z') / 1000 },
  { id: 8103, activity_number_enabled: true, activity_number: 3, reward_amount: 20, duration_seconds: 1200, participant_mode: 'ALL', participant_student_ids: [201, 202, 203, 204, 205, 206], started_at: Date.parse('2026-10-04T09:00:00Z') / 1000, status: 'CANCELLED', closed_at: Date.parse('2026-10-04T09:20:00Z') / 1000 },
  { id: 8104, activity_number_enabled: true, activity_number: 4, reward_amount: 10, duration_seconds: 86400, participant_mode: 'SELECTED', participant_student_ids: [201], started_at: Date.parse('2026-10-07T08:00:00Z') / 1000, status: 'ACTIVE', closed_at: 0 },
]

export const demoMovements: readonly MovementRecord[] = [
  { id: 7101, student_id: 201, amount: 120, type: 'ENTRY', reason: 'Reconocimiento de inicio', timestamp: Date.parse('2026-10-02T08:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7102, student_id: 202, amount: 65, type: 'ENTRY', reason: 'Participación en clase', timestamp: Date.parse('2026-10-03T10:30:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7103, student_id: 204, amount: 45, type: 'ENTRY', reason: 'Reto semanal', timestamp: Date.parse('2026-10-04T09:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7104, student_id: 203, amount: 45, type: 'ENTRY', reason: 'Reconocimiento de lectura', timestamp: Date.parse('2026-10-05T12:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7105, student_id: 205, amount: 35, type: 'ENTRY', reason: 'Saldo inicial de demostración', timestamp: Date.parse('2026-10-05T13:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7106, student_id: 201, amount: 15, type: 'ENTRY', reason: 'Actividad 2 · lectura', timestamp: Date.parse('2026-10-06T13:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7107, student_id: 202, amount: 15, type: 'ENTRY', reason: 'Actividad 2 · lectura', timestamp: Date.parse('2026-10-06T14:00:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7108, student_id: 201, amount: 10, type: 'ENTRY', reason: 'Actividad 4 · lectura', timestamp: Date.parse('2026-10-07T08:40:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7109, student_id: 201, amount: -20, type: 'EXIT', reason: 'Material de aula', timestamp: Date.parse('2026-10-07T09:15:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
  { id: 7110, student_id: 202, amount: -70, type: 'EXIT', reason: 'Compra previa ficticia para probar una anulación', timestamp: Date.parse('2026-10-07T09:30:00Z') / 1000, origin: 'DEMO', synced: false, schema_version: 1 },
]

export const demoClaims: readonly ActivityClaim[] = [
  { id: 9101, activity_id: 8102, student_id: 201, reward_amount: 15, claimed_at: Date.parse('2026-10-06T13:00:00Z') / 1000, movement_id: 7106, status: 'PAID', void_movement_id: 0 },
  { id: 9102, activity_id: 8102, student_id: 202, reward_amount: 15, claimed_at: Date.parse('2026-10-06T14:00:00Z') / 1000, movement_id: 7107, status: 'PAID', void_movement_id: 0 },
  { id: 9103, activity_id: 8104, student_id: 201, reward_amount: 10, claimed_at: Date.parse('2026-10-07T08:40:00Z') / 1000, movement_id: 7108, status: 'PAID', void_movement_id: 0 },
]
