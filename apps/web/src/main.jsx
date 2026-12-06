import { StrictMode } from 'react'
import { createRoot } from 'react-dom/client'
import { BrowserRouter } from 'react-router'
import './index.css'
import App from './App.jsx'
import { AuthProvider } from './auth.jsx'
import ErrorBoundary from './components/ErrorBoundary.jsx'
import { PreferencesProvider } from './preferences.jsx'

createRoot(document.getElementById('root')).render(
  <StrictMode>
    <ErrorBoundary>
      <PreferencesProvider>
        <BrowserRouter>
          <AuthProvider>
            <App />
          </AuthProvider>
        </BrowserRouter>
      </PreferencesProvider>
    </ErrorBoundary>
  </StrictMode>,
)

// Dev server is left alone so the cache never serves stale modules
if (import.meta.env.PROD && 'serviceWorker' in navigator) {
  window.addEventListener('load', () => navigator.serviceWorker.register('/sw.js'))
  // A push arrived (sw.js): live pages reload their data (useApi live mode)
  navigator.serviceWorker.addEventListener('message', (event) => {
    if (event.data?.type === 'cc:refresh') window.dispatchEvent(new Event('cc:refresh'))
  })
}
