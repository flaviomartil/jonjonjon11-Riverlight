// Node 24. Starts an isolated development server and always shuts it down.
import assert from 'node:assert/strict'
import { randomBytes, randomUUID } from 'node:crypto'
import { createServer } from 'vite'
import { ring, goal } from '../src/game.ts'

const server = await createServer({
  configFile: 'local/vite.config.mjs',
  server: { port: 0, strictPort: false, hmr: false },
  logLevel: 'error',
})
const clients = []
try {
  await server.listen()
  const base = server.resolvedUrls.local[0]
  const room = randomBytes(16).toString('hex')
  const get = async () => (await fetch(base + 'api/courts/' + room)).json()
  const make = async () => {
    const connection = randomUUID()
    const controller = new AbortController()
    clients.push(controller)
    const events = await fetch(base + 'api/events/' + connection, {
      signal: controller.signal,
    })
    assert.equal(events.status, 200)
    const post = async (path, data = {}, status = 200) => {
      const response = await fetch(base + 'api/' + path, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          entity_type: 'court',
          entity_id: room,
          connection_id: connection,
          ...data,
        }),
      })
      const result = await response.json()
      assert.equal(response.status, status, path + ' returned ' + JSON.stringify(result))
      return result
    }
    return { post, connection, events }
  }
  const group = []
  for (let i = 0; i < 4; i++) {
    const p = await make()
    const joined = await p.post('subscriptions')
    assert.equal(joined.slot, i)
    assert.equal(joined.court.players.length, i + 1)
    group.push(p)
  }
  const extra = await make()
  await extra.post('subscriptions', {}, 409)
  const view = await get()
  assert.equal(view.players.length, 4)
  for (const p of group) assert.ok(!JSON.stringify(view).includes(p.connection))

  await group[0].post('move', { point: { x: 2, y: 0 }, round: 0 }, 400)
  await group[0].post('move', { replay: true, round: 0 }, 400)
  assert.equal((await get()).round, 0)
  for (let round = 0; round < goal; round++) {
    const land = slot => group[slot].post('move', { point: ring(slot, round), round })
    await Promise.all([land(0), land(1), land(2)])
    assert.equal((await get()).round, round)
    await Promise.all([land(3), land(3)])
    assert.equal((await get()).round, round + 1)
  }
  await group[2].post('move', { replay: true, round: goal })
  assert.equal((await get()).round, 0)
  await Promise.all(group.map(p => p.post('subscriptions/remove')))
  assert.deepEqual((await get()).players, [])
  console.log('PASS: four players, seat limit, hidden IDs, bounds, five rounds, duplicate landings, replay and leave')
} finally {
  for (const c of clients) c.abort()
  await server.close()
}
