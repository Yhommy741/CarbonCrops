import { useCallback, useEffect, useRef, useState } from 'react'

const TOKEN_KEY = 'cc_token'

export function getToken() {
  try {
    return localStorage.getItem(TOKEN_KEY)
  } catch {
    return null
  }
}

export function setToken(token) {
  try {
    if (token) localStorage.setItem(TOKEN_KEY, token)
    else localStorage.removeItem(TOKEN_KEY)
  } catch {
    // storage blocked (private mode); the session just won't survive a reload
  }
}

function apiError(message, code, params) {
  return Object.assign(new Error(message), { code, params })
}

/** Call the FastAPI backend. `body` is sent as JSON, `form` as multipart (photos). */
export async function api(path, { method = 'GET', body, form } = {}) {
  const headers = {}
  const token = getToken()
  if (token) headers.Authorization = `Bearer ${token}`
  let payload = form
  if (body !== undefined) {
    headers['Content-Type'] = 'application/json'
    payload = JSON.stringify(body)
  }

  const res = await fetch(`/api${path}`, { method, headers, body: payload })
  if (res.status === 401 && token) {
    setToken(null)
    window.dispatchEvent(new Event('cc:logout'))
  }
  if (!res.ok) {
    let detail = null
    try {
      detail = (await res.json()).detail
    } catch {
      // not JSON
    }
    // API errors are {code, message}; <ErrorBox> translates the code (locales: errors.<code>)
    if (detail?.code) throw apiError(detail.message, detail.code)
    if (Array.isArray(detail)) throw apiError(detail.map((d) => d.msg).join(', ')) // validation errors
    throw apiError(detail || `HTTP ${res.status}`, 'http', { status: res.status })
  }
  return res.status === 204 ? null : res.json()
}

const LIVE_REFRESH_MS = 15_000

/**
 * GET `path` on mount and whenever it changes. Pass null to skip.
 * `live: true` keeps the data current without a page reload: it refetches quietly
 * (no loading state) every LIVE_REFRESH_MS while the tab is visible, when the tab
 * becomes visible again, and when a push notification arrives (sw.js -> 'cc:refresh').
 */
export function useApi(path, { live = false } = {}) {
  const [state, setState] = useState({ data: null, error: null, loading: true })
  const [version, setVersion] = useState(0)
  const quietRef = useRef(false)

  useEffect(() => {
    if (!path) return undefined
    let alive = true
    const quiet = quietRef.current
    quietRef.current = false
    if (!quiet) setState((s) => ({ ...s, loading: true }))
    api(path)
      .then((data) => alive && setState({ data, error: null, loading: false }))
      .catch((error) => {
        if (!alive) return
        // a failed background refresh keeps showing the last data
        if (quiet) setState((s) => ({ ...s, loading: false }))
        else setState({ data: null, error, loading: false })
      })
    return () => {
      alive = false
    }
  }, [path, version])

  useEffect(() => {
    if (!live || !path) return undefined
    const refresh = () => {
      if (document.visibilityState !== 'visible') return
      quietRef.current = true
      setVersion((v) => v + 1)
    }
    const timer = setInterval(refresh, LIVE_REFRESH_MS)
    window.addEventListener('cc:refresh', refresh)
    document.addEventListener('visibilitychange', refresh)
    return () => {
      clearInterval(timer)
      window.removeEventListener('cc:refresh', refresh)
      document.removeEventListener('visibilitychange', refresh)
    }
  }, [live, path])

  const reload = useCallback(() => setVersion((v) => v + 1), [])
  return { ...state, reload }
}

export const fileUrl = (path) => (path ? `/${path}` : null)
