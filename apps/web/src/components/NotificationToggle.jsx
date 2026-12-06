import { Bell, BellOff } from 'lucide-react'
import { useEffect, useState } from 'react'
import { usePreferences } from '../preferences.jsx'
import { disablePush, enablePush, pushEnabled, pushSupported } from '../push.js'

/** Header bell: turns Web Push alerts (low battery, pump water in) on/off for this browser. */
export default function NotificationToggle() {
  const { t } = usePreferences()
  const [on, setOn] = useState(false)
  const [busy, setBusy] = useState(false)
  const [error, setError] = useState(null)

  useEffect(() => {
    pushEnabled().then(setOn, () => setOn(false))
  }, [])

  if (!pushSupported()) return null

  async function toggle() {
    setBusy(true)
    setError(null)
    try {
      if (on) await disablePush()
      else await enablePush()
      setOn(!on)
    } catch (err) {
      setError(t(`notify.${err.code || 'failed'}`))
    } finally {
      setBusy(false)
    }
  }

  const Icon = on ? Bell : BellOff
  return (
    <span className="relative">
      <button
        type="button"
        onClick={toggle}
        disabled={busy}
        aria-pressed={on}
        title={error || t(on ? 'notify.turnOff' : 'notify.turnOn')}
        aria-label={t(on ? 'notify.turnOff' : 'notify.turnOn')}
        className="flex items-center rounded-lg p-1.5 text-nav-muted hover:bg-nav-hover hover:text-nav-ink disabled:opacity-50"
      >
        <Icon size={16} aria-hidden="true" className={on ? 'text-nav-ink' : undefined} />
      </button>
      {error && (
        <span role="alert" className="absolute right-0 top-full mt-1 w-56 rounded-lg bg-red-50 px-2 py-1 text-left text-xs text-red-800 shadow">
          {error}
        </span>
      )}
    </span>
  )
}
