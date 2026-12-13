import { db, ws, json, error } from '@appdeploy/sdk';

// Keep this pure scoring block identical to src/game.ts. The two builds are isolated.
export type Point = { x: number; y: number };
export type Player = Point & { slot: number };
export type Court = { rev: number; round: number; players: Player[] };
export const goal = 5;

export function ring(slot: number, round: number): Point {
  const angle = 2 * Math.PI * (slot / 4 + round * 0.382 - 0.092);
  return { x: Math.cos(angle) * 0.72, y: Math.sin(angle) * 0.72 };
}

export function onRing(p: Player, round: number) {
  const target = ring(p.slot, round);
  return Math.hypot(p.x - target.x, p.y - target.y) < 0.14;
}

export function start(slot: number): Player {
  return {
    slot,
    x: [-0.2, 0.2, -0.2, 0.2][slot],
    y: [0.17, 0.17, -0.17, -0.17][slot],
  };
}

type Member = Player & { connection: string };
type Room = { players: Member[]; rev: number; round: number };
type Request = {
  entity_id: string;
  entity_type: 'court';
  connection_id: string;
  point?: Point;
  replay?: boolean;
  round?: number;
};

export const valid = (id: string) =>
  typeof id === 'string' && /^[0-9a-f]{32}$/.test(id);

function parse(body: unknown): body is Request {
  const b = body as Request;
  return (
    b?.entity_type === 'court' &&
    valid(b.entity_id) &&
    typeof b.connection_id === 'string' &&
    /^[A-Za-z0-9+/_=.:~-]{3,256}$/.test(b.connection_id)
  );
}

export async function read(id: string) {
  const [room] = await db.get<Room>('courts', [id], { consistent: true });
  return room;
}

// Never expose connection IDs in the HTTP or WebSocket snapshots.
export function view(room: Room): Court {
  return {
    rev: room.rev,
    round: room.round,
    players: room.players.map(({ slot, x, y }) => ({ slot, x, y })),
  };
}

async function notifySubscribers(id: string, room: Room) {
  if (room.players.length === 0) return;
  await ws.send(
    room.players.map(p => p.connection),
    {
      v: 1,
      type: 'entity.update',
      payload: { entity_type: 'court', entity_id: id, data: view(room) },
    }
  );
}

// Compare the revision on every write so simultaneous landings count exactly once.
async function edit(
  id: string,
  action: (room: Room) => boolean,
  create = false
) {
  for (let attempt = 0; attempt < 5; attempt++) {
    const previous = await read(id);
    if (!previous && !create) return null;
    const next: Room = previous ?? { rev: 0, round: 0, players: [] };
    if (!action(next)) return next;
    const rev = next.rev;
    next.rev++;
    const [ok] = previous
      ? await db.tx.update(
          'courts',
          [{ id, record: { ...next }, if: { rev } }],
          { patch: true }
        )
      : await db.tx.add('courts', [{ id, ...next }]);
    if (ok) {
      await notifySubscribers(id, next);
      return next;
    }
  }
  throw new Error('Court busy. Please reconnect.');
}

export async function subscribe(body: unknown) {
  if (!parse(body)) return error('Invalid link or session', 400);
  const { entity_id: id, connection_id: connection } = body;
  const room = await edit(
    id,
    state => {
      const slot = [0, 1, 2, 3].find(
        s => !state.players.some(p => p.slot === s)
      );
      if (
        slot === undefined ||
        state.players.some(p => p.connection === connection)
      )
        return false;
      state.players.push({ ...start(slot), connection });
      return true;
    },
    true
  );
  const me = room?.players.find(p => p.connection === connection);
  if (!room || !me) return error('The court is full', 409);
  await db.tx.update('attendance', [{ id: connection, record: { court: id } }]);
  return json({ slot: me.slot, court: view(room) });
}

async function remove(id: string, connection: string) {
  await edit(id, state => {
    const remaining = state.players.filter(p => p.connection !== connection);
    if (remaining.length === state.players.length) return false;
    state.players = remaining;
    if (!remaining.length) state.round = 0;
    return true;
  });
  await db.delete('attendance', [connection]);
}

export async function removeSubscriptionsByConnection(connection: string) {
  const [entry] = await db.get<{ court: string }>('attendance', [connection], {
    consistent: true,
  });
  if (entry) await remove(entry.court, connection);
}

export async function leave(body: unknown) {
  if (!parse(body)) return error('Invalid session', 400);
  await remove(body.entity_id, body.connection_id);
  return json({ ok: true });
}

export async function change(body: unknown) {
  if (!parse(body)) return error('Invalid session', 400);
  const { entity_id, connection_id, point, replay, round } = body;
  if (replay === true && (round !== goal || point !== undefined))
    return error('Finish all five rings before replaying', 400);
  if (
    replay !== true &&
    (!point ||
      !Number.isFinite(point.x) ||
      !Number.isFinite(point.y) ||
      Math.hypot(point.x, point.y) > 1.001)
  )
    return error('Move outside court', 400);
  const room = await edit(entity_id, state => {
    const me = state.players.find(
      player => player.connection === connection_id
    );
    if (!me || round !== state.round) return false;
    if (replay === true && round === goal) {
      state.round = 0;
      state.players = state.players.map(p => ({
        ...start(p.slot),
        connection: p.connection,
      }));
      return true;
    }
    if (!point || round === goal) return false;
    me.x = point.x;
    me.y = point.y;
    if (
      state.players.length >= 2 &&
      state.players.every(p => onRing(p, state.round))
    )
      state.round++;
    return true;
  });
  if (!room?.players.some(p => p.connection === connection_id))
    return error('Reconnect', 403);
  return json(view(room));
}
