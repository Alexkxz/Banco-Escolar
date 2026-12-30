import { useEffect, useState } from 'react'
import { NavLink, Outlet, useLocation } from 'react-router-dom'
import { Bell, ChevronLeft, Menu, Moon, Sun, Type, X } from 'lucide-react'
import { appRoutes } from '../app/navigation'
import { DevelopmentBadge } from '../components/DevelopmentBadge'
import logo from '../assets/edukdata.png'
import emblem from '../assets/edukdata-icono.png'
import { StudentPhotoProvider } from '../students/StudentPhotoContext'

type Theme = 'light' | 'dark'
const textSizes = [100, 115, 130, 150]
const readTextSize = () => textSizes.find((size) => size === Number(localStorage.getItem('panel-text-size'))) ?? 100
const groups = ['GENERAL', 'GESTIÓN', 'SISTEMA'] as const

function readTheme(): Theme {
  const stored = localStorage.getItem('panel-theme')
  if (stored === 'light' || stored === 'dark') return stored
  return typeof window.matchMedia === 'function' && window.matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light'
}

export function AppLayout() {
  return <StudentPhotoProvider><AppLayoutFrame /></StudentPhotoProvider>
}

function AppLayoutFrame() {
  const [theme, setTheme] = useState<Theme>(readTheme)
  const [textSize, setTextSize] = useState(readTextSize)
  const nextSize = textSizes[(textSizes.indexOf(textSize) + 1) % textSizes.length]
  const [collapsed, setCollapsed] = useState(() => localStorage.getItem('panel-sidebar-collapsed') === 'true')
  const [menuOpen, setMenuOpen] = useState(false)
  const location = useLocation()
  const current = appRoutes.find((route) => route.path === location.pathname)
    ?? (['/alumnos/', '/cuentas/', '/movimientos/', '/actividades/', '/cobros/'].some((prefix) => location.pathname.startsWith(prefix))
      ? appRoutes.find((route) => route.path === location.pathname.split('/').slice(0, 2).join('/'))
      : undefined)
  useEffect(() => { document.documentElement.dataset.theme = theme; localStorage.setItem('panel-theme', theme) }, [theme])
  useEffect(() => { document.documentElement.style.setProperty('--text-zoom', String(textSize / 100)); localStorage.setItem('panel-text-size', String(textSize)) }, [textSize])
  useEffect(() => { setMenuOpen(false) }, [location.pathname])
  useEffect(() => {
    if (!menuOpen) return
    const closeOnEscape = (event: KeyboardEvent) => { if (event.key === 'Escape') setMenuOpen(false) }
    window.addEventListener('keydown', closeOnEscape)
    return () => window.removeEventListener('keydown', closeOnEscape)
  }, [menuOpen])

  const toggleCollapsed = () => setCollapsed((value) => { localStorage.setItem('panel-sidebar-collapsed', String(!value)); return !value })
  const closeMenu = () => setMenuOpen(false)

  return <div className={`app-shell ${collapsed ? 'sidebar-collapsed' : ''}`}>
    <aside id="primary-sidebar" className={`sidebar ${menuOpen ? 'sidebar-open' : ''}`} aria-label="Menú lateral">
      <div className="brand"><div className="brand-logo-frame"><img className="brand-wordmark" src={logo} alt="eduKdata" /><img className="brand-emblem" src={emblem} alt="" /></div><span className="brand-caption">PANEL MAESTRO</span></div>
      <nav className="side-nav" aria-label="Navegación principal">
        {groups.map((group) => <div className="nav-group" key={group}>
          <div className="side-section-label">{group}</div>
          {appRoutes.filter((route) => route.group === group).map(({ path, label, icon: Icon }) => <NavLink key={path} to={path} title={collapsed ? label : undefined} onClick={closeMenu} className={({ isActive }) => `nav-link ${isActive ? 'active' : ''}`}>
            <Icon size={19} strokeWidth={1.8} aria-hidden="true" /><span className="nav-label">{label}</span>
          </NavLink>)}
        </div>)}
      </nav>
      <div className="sidebar-footer"><span className="footer-mark" aria-hidden="true">eK</span><div className="footer-copy"><strong>Datos locales</strong><span>Sin conexión a la terminal</span></div></div>
    </aside>
    {menuOpen && <button className="mobile-scrim" aria-label="Cerrar menú" onClick={closeMenu} />}
    <div className="main-column">
      <header className="topbar">
        <button className="icon-button menu-toggle" aria-label={menuOpen ? 'Cerrar menú' : 'Abrir menú'} aria-expanded={menuOpen} aria-controls="primary-sidebar" onClick={() => setMenuOpen((value) => !value)}>{menuOpen ? <X size={20} /> : <Menu size={20} />}</button>
        <button className="icon-button collapse-toggle" aria-label={collapsed ? 'Expandir menú lateral' : 'Contraer menú lateral'} aria-expanded={!collapsed} onClick={toggleCollapsed}><ChevronLeft size={18} /></button>
        <div className="topbar-context"><span>Panel Maestro</span><span className="crumb-separator" aria-hidden="true">/</span><strong>{current?.label ?? 'Página no encontrada'}</strong><small>{current?.description ?? 'La dirección solicitada no está disponible'}</small></div>
        <div className="top-actions"><span className="demo-indicator"><i /><span className="demo-label-full">DATOS LOCALES</span><span className="demo-label-compact" aria-hidden="true">LOCAL</span></span><span className="version-label">DESARROLLO</span><button className="icon-button reserved-action" aria-label="Notificaciones, próximamente" title="Área reservada para futuras notificaciones" disabled><Bell size={18} /></button><button className="theme-toggle" onClick={() => setTextSize(nextSize)} aria-label={`Tamaño de letra ${textSize} %. Cambiar a ${nextSize} %`} title={`Tamaño de letra: ${textSize} %. Clic para ${nextSize} %`}><Type size={17} /><span>{textSize} %</span></button><button className="theme-toggle" onClick={() => setTheme((value) => value === 'light' ? 'dark' : 'light')} aria-label={`Cambiar a tema ${theme === 'light' ? 'oscuro' : 'claro'}`} title={`Tema ${theme === 'light' ? 'oscuro' : 'claro'}`}>{theme === 'light' ? <Moon size={17} /> : <Sun size={17} />}<span>{theme === 'light' ? 'Oscuro' : 'Claro'}</span></button><span className="session-placeholder">Sesión sin iniciar</span></div>
      </header>
      <main className="page-content"><Outlet /></main>
      <footer className="page-footer"><span>eduKdata · Panel Maestro</span><DevelopmentBadge /><span>Panel local</span></footer>
    </div>
  </div>
}
