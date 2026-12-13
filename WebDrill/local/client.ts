// This adapter is only loaded by the local Vite config.
async function request(path: string, payload?: unknown) {
  const response = await fetch(path, payload === undefined ? {} : {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  })
  if (!response.ok) throw Object.assign(new Error(response.statusText), { response })
  return { data: await response.json() }
}
export const api = { get: request, post: request }

type Update = { type: string; payload?: { entity_id: string; entity_type: string; data: any } }

export const ws = {
  connect() {
    const connectionId = crypto.randomUUID()
    const stream = new EventSource('/api/events/' + connectionId)
    const messages = new Set<(msg: Update) => void>()
    const closed = new Set<() => void>()
    const errors = new Set<() => void>()
    stream.onmessage = event => messages.forEach(fn => fn(JSON.parse(event.data)))
    const ready = new Promise<void>((resolve, reject) => {
      stream.onopen = () => resolve()
      stream.onerror = () => {
        stream.close()
        reject(new Error('Start the local Vite server to use shared rooms.'))
        errors.forEach(fn => fn())
      }
    })
    return {
      connectionId, ready,
      onMessage: (fn: (msg: Update) => void) => messages.add(fn),
      onClose: (fn: () => void) => closed.add(fn),
      onError: (fn: () => void) => errors.add(fn),
      disconnect() {
        stream.close()
        closed.forEach(fn => fn())
      },
    }
  },
}
