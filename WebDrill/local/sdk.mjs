// Minimal in-memory substitutes for methods used by the shared room logic.
// The hosted service supplies its own database and WebSocket implementation.
export const peers = new Map()
const records = new Map()
const key = (table, id) => table + '/' + id
export const json = data => ({ status: 200, data })
export const error = (message, status) => ({ status, data: { message } })

export const ws = {
  async send(ids, payload) {
    for (const id of ids) peers.get(id)?.write('data: ' + JSON.stringify(payload) + '\n\n')
    return { ok: true }
  },
}

export const db = {
  async get(table, ids) {
    return ids.map(id => structuredClone(records.get(key(table, id)) ?? null))
  },
  async delete(table, ids) {
    return ids.map(id => records.delete(key(table, id)))
  },
  tx: {
    async add(table, input) {
      return input.map(({ id, ...record }) => {
        if (records.has(key(table, id))) return null
        records.set(key(table, id), structuredClone(record))
        return id
      })
    },
    async update(table, input, options = {}) {
      return input.map(({ id, record, if: condition }) => {
        const stored = records.get(key(table, id))
        if (options.patch && !stored) return false
        if (condition && stored?.rev !== condition.rev) return false
        records.set(key(table, id), structuredClone(options.patch ? { ...stored, ...record } : record))
        return true
      })
    },
  },
}
