import { fileURLToPath } from 'node:url'
import { defineConfig } from 'vite'
import react from '@vitejs/plugin-react'

// Development only. Keep the local, in-memory simulation on the loopback interface.
const here = name => fileURLToPath(new URL(name, import.meta.url))

function services(server) {
  server.middlewares.use(async (req, res, next) => {
    if (!req.url?.startsWith('/api/')) return next()
    const path = new URL(req.url, 'http://127.0.0.1').pathname
    const reply = (status, value) => {
      res.writeHead(status, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' })
      res.end(JSON.stringify(value))
    }
    try {
      const api = await server.ssrLoadModule('/backend/realtime-subscribers.ts')
      const sdk = await server.ssrLoadModule('/local/sdk.mjs')
      if (req.method === 'GET' && path.startsWith('/api/events/')) {
        const id = path.slice('/api/events/'.length)
        if (!/^[a-f0-9-]{36}$/.test(id) || sdk.peers.has(id)) return reply(400, {})
        res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-store' })
        sdk.peers.set(id, res)
        res.write(': connected\n\n')
        res.on('close', () => {
          sdk.peers.delete(id)
          void api.removeSubscriptionsByConnection(id).catch(console.error)
        })
        return
      }
      if (req.method === 'GET' && path.startsWith('/api/courts/')) {
        const id = path.slice('/api/courts/'.length)
        if (!api.valid(id)) return reply(400, {})
        const state = await api.read(id)
        return reply(200, state ? api.view(state) : { rev: 0, round: 0, players: [] })
      }
      const routes = {
        '/api/subscriptions': api.subscribe,
        '/api/subscriptions/remove': api.leave,
        '/api/move': api.change,
      }
      if (req.method !== 'POST' || !(path in routes)) return reply(404, {})
      if (req.headers['content-type'] !== 'application/json') return reply(415, {})
      let source = ''
      for await (const chunk of req) {
        source += chunk
        if (source.length > 4096) return reply(413, {})
      }
      const body = JSON.parse(source)
      if (!sdk.peers.has(body.connection_id)) return reply(403, {})
      const result = await routes[path](body)
      reply(result.status, result.data)
    } catch (err) {
      console.error(err)
      if (!res.headersSent) reply(400, { message: 'Local server failed to apply a move' })
    }
  })
}

export default defineConfig({
  plugins: [react(), { name: 'local-practice', configureServer: services }],
  resolve: { alias: {
    '@appdeploy/client': here('./client.ts'),
    '@appdeploy/sdk': here('./sdk.mjs'),
  }},
  server: { host: '127.0.0.1', port: 5173, strictPort: true, cors: false },
})
