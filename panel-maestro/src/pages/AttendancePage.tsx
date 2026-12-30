import { useEffect, useMemo, useState } from 'react'
import { Link } from 'react-router-dom'
import { Button, Card } from '../components/ui'
import { SchoolApplicationReview } from '../components/SchoolApplicationReview'
import { DemoPanelDataService } from '../services/DemoPanelDataService'
import { demoPanelService } from '../services/demoPanelService'
import { attendanceAmount, schoolDateAt, type AttendanceRecord, type AttendanceRules, type SchoolApplication } from '../services/schoolDomain'
import { movementDateFormatter, PANEL_TIME_ZONE } from '../services/movementQueries'
import type { Student } from '../models/domain'

import { shortName } from '../evaluation/names'
import './attendance.css'

type State = { status: 'loading' } | { status: 'error' } | { status: 'ready'; students: readonly Student[]; records: AttendanceRecord[]; applications: SchoolApplication[]; rules: AttendanceRules }
const nowDate = () => schoolDateAt(Date.now())

export function AttendancePage({ service = demoPanelService as DemoPanelDataService }: { service?: DemoPanelDataService }) {
  const [state, setState] = useState<State>({ status: 'loading' }); const [attempt, setAttempt] = useState(0); const [date, setDate] = useState(nowDate()); const [reasonDraft, setReasonDraft] = useState<Record<number, string>>({}); const [errors, setErrors] = useState<Record<number, string>>({}); const [notice, setNotice] = useState('')
  const reload = () => setAttempt((value) => value + 1)
  useEffect(() => { let live = true; setState({ status: 'loading' }); Promise.all([service.getStudents(), service.getAttendanceRecords(), service.getSchoolApplications(), service.getSchoolRules()]).then(([students, records, applications, rules]) => { if (live) setState({ status: 'ready', students, records, applications, rules: rules.attendance }) }).catch(() => { if (live) setState({ status: 'error' }) }); return () => { live = false } }, [service, attempt])
  useEffect(() => { if (state.status !== 'ready') return; setReasonDraft(Object.fromEntries(state.students.map((student) => [student.student_id, state.records.find((entry) => entry.student_id === student.student_id && entry.school_date === date)?.justification ?? '']))) }, [state, date])
  const recordsForDate = useMemo(() => state.status === 'ready' ? state.records.filter((record) => record.school_date === date) : [], [state, date])
  const today = date === nowDate()
  const markArrival = async (id: number) => { setErrors((value) => ({ ...value, [id]: '' })); setNotice(''); try { await service.markDemoArrival(id); setNotice('Llegada registrada con la hora actual de la computadora; no proviene de NFC.'); reload() } catch (reason) { setErrors((value) => ({ ...value, [id]: reason instanceof Error ? reason.message : 'No se registró la llegada.' })) } }
  const saveStatus = async (student: Student, status: AttendanceRecord['status']) => {
    setErrors((value) => ({ ...value, [student.student_id]: '' })); setNotice('')
    try { await service.saveAttendanceStatus(student.student_id, date, status, reasonDraft[student.student_id] ?? ''); setNotice(`Asistencia de ${student.name} actualizada.`); reload() }
    catch (reason) { setErrors((value) => ({ ...value, [student.student_id]: reason instanceof Error ? reason.message : 'No se guardó la asistencia.' })) }
  }
  const count = (status: AttendanceRecord['status']) => recordsForDate.filter((record) => record.status === status).length
  return <>
    <h1 className="att-hidden">Asistencia</h1>
    {state.status === 'loading' && <Card role="status">Cargando asistencia…</Card>}
    {state.status === 'error' && <Card role="alert"><strong>No se pudo consultar asistencia.</strong><p>El error no se considera una colección vacía.</p><Button variant="primary" onClick={reload}>Reintentar</Button></Card>}
    {state.status === 'ready' && <Card className="att-card">
      <div className="att-bar">
        <h2>Lista del día escolar</h2>
        <label>Fecha escolar<input type="date" value={date} onChange={(event) => setDate(event.target.value)} /></label>
        <ul className="att-counts" aria-label="Resumen del día">
          <li className="att-ok">Presentes <strong>{count('PRESENT')}</strong></li>
          <li className="att-late">Retardos <strong>{count('LATE')}</strong></li>
          <li className="att-bad">Faltas <strong>{count('ABSENT_UNJUSTIFIED')}</strong></li>
          <li>Justificadas <strong>{count('ABSENT_JUSTIFIED')}</strong></li>
          <li>Sin registrar <strong>{state.students.length - recordsForDate.length}</strong></li>
        </ul>
      </div>
      {notice && <p className="school-success" role="status">{notice}</p>}
      <div className="att-list">{state.students.map((student) => {
        const id = student.student_id
        const record = recordsForDate.find((entry) => entry.student_id === id) ?? null
        const matching = record ? state.applications.filter((app) => app.record_type === 'ATTENDANCE' && app.record_id === record.id && app.indicator === 'ATTENDANCE') : []
        const currentAdjustment = record ? attendanceAmount(record, state.records, state.rules) : null
        const mismatch = matching.some((app) => app.signature !== currentAdjustment?.signature || app.record_version !== record?.version)
        const arrival = record?.arrival_at ?? null
        const arrived = record?.status === 'PRESENT' || record?.status === 'LATE'
        return <article className="attendance-row" key={id}>
          <div className="att-name"><strong title={student.name}>{shortName(student.name, state.students.map((s) => s.name), 4)}</strong><span>{student.grade}°{student.group && ` ${student.group}`}{!record && ' · Sin registrar'}{arrival !== null && <> · <time dateTime={new Date(arrival * 1000).toISOString()} title={`Captura ${movementDateFormatter.format(arrival * 1000)} · ${PANEL_TIME_ZONE}`}>Llegó {new Date(arrival * 1000).toLocaleTimeString('es-MX', { timeZone: PANEL_TIME_ZONE, hour: 'numeric', minute: '2-digit' })}</time></>}</span></div>
          <div className="att-status" role="group" aria-label={`Asistencia de ${student.name}`}>
            <button type="button" className={record?.status === 'LATE' ? 'att-late' : 'att-ok'} aria-pressed={arrived} disabled={arrival === null && !today} title={arrival === null && !today ? 'La llegada solo se marca el día de hoy' : 'Marcar llegada'} onClick={() => (arrival === null ? markArrival(id) : saveStatus(student, 'PRESENT'))}>{record?.status === 'LATE' ? 'Retardo' : 'Llegó'}</button>
            <button type="button" className="att-bad" aria-pressed={record?.status === 'ABSENT_UNJUSTIFIED'} onClick={() => saveStatus(student, 'ABSENT_UNJUSTIFIED')}>Falta</button>
            <button type="button" aria-pressed={record?.status === 'ABSENT_JUSTIFIED'} onClick={() => saveStatus(student, 'ABSENT_JUSTIFIED')}>Justificada</button>
          </div>
          <div className="att-extra">
            {record?.status === 'ABSENT_JUSTIFIED' && <input aria-label={`Motivo de justificación de ${student.name}`} placeholder="Motivo (opcional), Enter para guardar" value={reasonDraft[id] ?? ''} onChange={(event) => setReasonDraft((current) => ({ ...current, [id]: event.target.value }))} onKeyDown={(event) => { if (event.key === 'Enter') saveStatus(student, 'ABSENT_JUSTIFIED') }} onBlur={() => { if ((reasonDraft[id] ?? '').trim() !== record.justification) saveStatus(student, 'ABSENT_JUSTIFIED') }} />}
            {currentAdjustment && record && <><span className="att-amount" title={currentAdjustment.label}>{currentAdjustment.amount > 0 ? '+' : ''}{currentAdjustment.amount} Áureos</span><SchoolApplicationReview service={service} recordType="ATTENDANCE" recordId={record.id} studentId={id} indicator="ATTENDANCE" alreadyApplied={matching.length > 0} onApplied={reload} linkLabel="Ajuste manual" /></>}
            {matching.map((application) => <p className="school-application-meta" key={application.id}>Aplicación {application.id} · {application.result_label} · asistencia v{application.attendance_rules_version} · {application.amount} Áureos · movimiento {application.movement_id ?? 'ninguno'}.</p>)}
          </div>
          {errors[id] && <p className="school-error att-wide" role="alert">{errors[id]}</p>}
          {mismatch && <p className="school-warning att-wide" role="status">La asistencia ya aplicada cambió desde su registro. El movimiento se conserva; no se devuelve ni recalcula. <Link to={`/alumnos/${id}?schoolRecord=${record!.id}&schoolIndicator=ATTENDANCE`}>Usar ajuste manual PM.7A con referencia a la asistencia</Link>.</p>}
        </article>
      })}</div>
      <p className="att-note">Se guarda al tocar el botón, solo en este navegador (no se sincroniza con la terminal). «Sin registrar» no cuenta como falta. La llegada usa la hora de esta computadora, no una lectura NFC.</p>
    </Card>}
  </>
}
