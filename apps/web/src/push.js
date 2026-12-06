// Web Push: turn notifications on/off for this browser (services/api/app/routers/push.py).
// Needs the service worker (registered in production builds, see main.jsx) and HTTPS
// (localhost is fine). On iPhone, only after "Add to Home Screen" (iOS 16.4+).
import { api } from './api.js'

export function pushSupported() {
  return 'serviceWorker' in navigator && 'PushManager' in window && 'Notification' in window
}

async function registration() {
  const reg = await navigator.serviceWorker.getRegistration()
  if (!reg) throw Object.assign(new Error('Service worker not running'), { code: 'push_no_sw' })
  return reg
}

function keyBytes(base64url) {
  const pad = '='.repeat((4 - (base64url.length % 4)) % 4)
  const raw = atob((base64url + pad).replace(/-/g, '+').replace(/_/g, '/'))
  return Uint8Array.from(raw, (c) => c.charCodeAt(0))
}

/** true if this browser is subscribed */
export async function pushEnabled() {
  if (!pushSupported() || Notification.permission !== 'granted') return false
  const reg = await navigator.serviceWorker.getRegistration()
  return Boolean(reg && (await reg.pushManager.getSubscription()))
}

/** Ask permission, subscribe, register with the API, and send a test notification. */
export async function enablePush() {
  const permission = await Notification.requestPermission()
  if (permission !== 'granted') throw Object.assign(new Error('Permission denied'), { code: 'push_denied' })

  const { public_key: publicKey } = await api('/push/public-key')
  if (!publicKey) throw Object.assign(new Error('Not set up on the server'), { code: 'push_not_configured' })

  const reg = await registration()
  const sub =
    (await reg.pushManager.getSubscription()) ||
    (await reg.pushManager.subscribe({ userVisibleOnly: true, applicationServerKey: keyBytes(publicKey) }))
  await api('/push/subscribe', { method: 'POST', body: sub.toJSON() })
  await api('/push/test', { method: 'POST' })
}

export async function disablePush() {
  const reg = await navigator.serviceWorker.getRegistration()
  const sub = reg && (await reg.pushManager.getSubscription())
  if (!sub) return
  await api('/push/unsubscribe', { method: 'POST', body: { endpoint: sub.endpoint } })
  await sub.unsubscribe()
}
