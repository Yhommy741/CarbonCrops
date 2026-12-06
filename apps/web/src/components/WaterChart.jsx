import { usePreferences } from '../preferences.jsx'

const W = 640
const DRY_LINE_CM = -15
// Tailwind color variables, so the chart follows the light/dark theme
const PHASE_FILL = {
  flooded: 'var(--color-sky-100)',
  reflood: 'var(--color-sky-100)',
  drying: 'var(--color-amber-100)',
  final_drain: 'var(--color-stone-100)',
  no_data: 'var(--color-red-100)',
}
const MUTED = 'var(--color-stone-500)'
const LINE = 'var(--color-sky-700)'
const DANGER = 'var(--color-red-600)'

const time = (v) => new Date(v).getTime()

/**
 * IoT water level over time. 0 = soil surface; below -15 cm the field should be refilled.
 * `phases` are the AWD phases the API detected from the same readings.
 */
export default function WaterChart({ series, phases = [], compact = false }) {
  const { t, fmt } = usePreferences()
  const points = series.map((p) => ({ t: time(p.t), v: Number(p.level) }))
  if (points.length === 0) {
    return <p className="py-6 text-center text-sm text-stone-500">{t('water.chartEmpty')}</p>
  }

  const H = compact ? 72 : 220
  const pad = compact ? { l: 2, r: 2, t: 4, b: 4 } : { l: 40, r: 8, t: 12, b: 26 }
  // Phases end at a date; draw the last day through its end
  const phaseEnd = (ph) => (ph.end_date ? time(ph.end_date) + 86_400_000 : points[points.length - 1].t)

  let t0 = points[0].t
  let t1 = points[points.length - 1].t
  if (!compact) {
    for (const ph of phases) {
      t0 = Math.min(t0, time(ph.start_date))
      t1 = Math.max(t1, phaseEnd(ph))
    }
  }
  if (t1 === t0) t1 = t0 + 3_600_000
  const values = points.map((p) => p.v)
  const vMin = Math.min(-20, ...values)
  const vMax = Math.max(10, ...values)

  const x = (tm) => pad.l + ((tm - t0) / (t1 - t0)) * (W - pad.l - pad.r)
  const y = (v) => pad.t + ((vMax - v) / (vMax - vMin)) * (H - pad.t - pad.b)

  // Break the line where the sensor was offline for more than half a day
  let line = ''
  points.forEach((p, i) => {
    const jump = i === 0 || p.t - points[i - 1].t > 12 * 3_600_000
    line += `${jump ? 'M' : 'L'}${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}`
  })
  const last = points[points.length - 1]

  return (
    <svg viewBox={`0 0 ${W} ${H}`} className="h-auto w-full" role="img" aria-label={t('water.chartLabel')}>
      {!compact &&
        phases.map((ph) => {
          const a = Math.max(x(time(ph.start_date)), pad.l)
          const b = Math.min(x(phaseEnd(ph)), W - pad.r)
          if (b <= a) return null
          return (
            <g key={ph.start_date}>
              <rect x={a} y={pad.t} width={b - a} height={H - pad.t - pad.b} fill={PHASE_FILL[ph.phase_type]} />
              {b - a > 50 && (
                <text x={a + 4} y={pad.t + 12} fontSize="11" fill={MUTED}>
                  {t(`phase.${ph.phase_type}`)}
                </text>
              )}
            </g>
          )
        })}

      {/* soil surface and AWD refill threshold */}
      <line x1={pad.l} x2={W - pad.r} y1={y(0)} y2={y(0)} stroke="var(--color-stone-400)" strokeDasharray="4 3" />
      <line x1={pad.l} x2={W - pad.r} y1={y(DRY_LINE_CM)} y2={y(DRY_LINE_CM)} stroke={DANGER} strokeDasharray="4 3" strokeOpacity="0.6" />
      {!compact && (
        <g fontSize="11" fill={MUTED} textAnchor="end">
          <text x={pad.l - 6} y={y(0) + 4}>0</text>
          <text x={pad.l - 6} y={y(DRY_LINE_CM) + 4} fill={DANGER}>{DRY_LINE_CM}</text>
          <text x={pad.l - 6} y={y(vMax) + 4}>{Math.round(vMax)}</text>
          <text x={pad.l - 6} y={y(vMin) + 4}>{Math.round(vMin)}</text>
          {/* under 2 days of data: dates alone would be the same, so show the time too */}
          <text x={pad.l} y={H - 8} textAnchor="start">{t1 - t0 < 2 * 86_400_000 ? fmt.dateTime(t0) : fmt.shortDate(t0)}</text>
          <text x={W - pad.r} y={H - 8}>{t1 - t0 < 2 * 86_400_000 ? fmt.dateTime(t1) : fmt.shortDate(t1)}</text>
        </g>
      )}

      <path d={line} fill="none" stroke={LINE} strokeWidth={compact ? 2 : 1.5} strokeLinejoin="round" />
      <circle cx={x(last.t)} cy={y(last.v)} r="4" fill={LINE} />
    </svg>
  )
}
