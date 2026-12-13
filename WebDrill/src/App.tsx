import { useEffect, useRef, useState } from 'react';
import type { PointerEvent } from 'react';
import {
  Check,
  Copy,
  Diamond,
  Hexagon,
  LogOut,
  RotateCcw,
  Triangle,
  Circle,
  Users,
  X,
  Volume2,
  VolumeX,
} from 'lucide-react';
import { api, ws } from '@appdeploy/client';
import { backdrop, drawFrame } from './court';
import {
  blank,
  clamp,
  colors,
  geometry,
  goal,
  names,
  onRing,
  ring,
} from './game';
import type { Court, Player, Point } from './game';

const symbols = [Diamond, Triangle, Hexagon, Circle];
const keys: Record<string, number[]> = {
  arrowleft: [-1, 0],
  a: [-1, 0],
  arrowright: [1, 0],
  d: [1, 0],
  arrowup: [0, -1],
  w: [0, -1],
  arrowdown: [0, 1],
  s: [0, 1],
};
const requested = () =>
  location.hash.match(/^#court=([a-f0-9]{32})$/)?.[1] || '';
const session = (id: string, connection: string) => ({
  entity_id: id,
  entity_type: 'court',
  connection_id: connection,
});
type Connection = ReturnType<typeof ws.connect>;
const failure = (err: unknown) => {
  const status = (err as { response?: { status?: number } })?.response?.status;
  if (status === 409) return 'This court already has four players.';
  if (status === 429)
    return 'The shared court has reached its usage limit. Try solo practice.';
  return 'The room connection was interrupted. Rejoin or continue solo.';
};

function App() {
  const [court, setCourt] = useState<Court>(blank);
  const [room, setRoom] = useState(requested);
  const [slot, setSlot] = useState(0);
  const [connected, setConnected] = useState(false);
  const [retry, setRetry] = useState(0);
  const [issue, setIssue] = useState('');
  const [invite, setInvite] = useState(false);
  const [copy, setCopy] = useState('Copy link');
  const [target, setTarget] = useState<Point | null>(null);
  const [saving, setSaving] = useState(false);
  const [sound, setSound] = useState(false);
  const [box, setBox] = useState(() => geometry(innerWidth, innerHeight));
  const canvas = useRef<HTMLCanvasElement>(null);
  const conn = useRef<Connection | null>(null);
  const audio = useRef<AudioContext | null>(null);
  const landing = useRef<number | undefined>(undefined);
  const linkInput = useRef<HTMLInputElement>(null);
  const players = useRef<Player[]>([]);
  const me = court.players.find(p => p.slot === slot);
  const done = court.round === goal;
  const ready = !!me && onRing(me, court.round);
  const alone = !!room && court.players.length < 2;
  const locked = saving || invite || !!issue || (!!room && !connected);
  const MyIcon = symbols[slot];
  const url = location.origin + location.pathname + '#court=' + room;

  useEffect(() => {
    players.current = court.players.map(p =>
      p.slot === slot && target ? { ...p, ...target } : p
    );
  }, [court, slot, target]);

  useEffect(() => {
    const board = canvas.current!;
    const layer = document.createElement('canvas');
    const sprites = new Map<number, Player & { flip: number }>();
    const quiet = matchMedia('(prefers-reduced-motion: reduce)').matches;
    const resize = () => {
      const w = board.clientWidth,
        h = board.clientHeight;
      if (!w || !h) return;
      const dpi = Math.min(devicePixelRatio, 2);
      backdrop(layer, w, h, dpi);
      board.width = layer.width;
      board.height = layer.height;
      setBox(geometry(w, h));
    };
    resize();
    const observer = new ResizeObserver(resize);
    observer.observe(board);
    let prev = 0;
    let raf = 0;
    function frame(now: number) {
      const dt = (now - prev) / 1000;
      if (dt > (quiet ? 0.08 : 0.016)) {
        drawFrame(
          board,
          layer,
          sprites,
          players.current,
          Math.min(dt, 0.05),
          quiet ? 0 : now / 1000,
          quiet
        );
        prev = now;
      }
      raf = requestAnimationFrame(frame);
    }
    raf = requestAnimationFrame(frame);
    return () => {
      observer.disconnect();
      cancelAnimationFrame(raf);
    };
  }, []);

  function apply(snapshot: Court) {
    setCourt(old => (snapshot.rev > old.rev ? snapshot : old));
  }

  useEffect(() => {
    const hash = () => {
      setInvite(false);
      setRoom(requested());
    };
    window.addEventListener('hashchange', hash);
    return () => {
      window.removeEventListener('hashchange', hash);
      conn.current?.disconnect();
      window.clearTimeout(landing.current);
      void audio.current?.close();
    };
  }, []);

  useEffect(() => {
    setCourt(blank());
    setTarget(null);
    setSaving(false);
    setIssue('');
    setConnected(false);
    setSlot(0);
    window.clearTimeout(landing.current);
    if (!room) return;
    let active = true;
    let socket: Connection | null = null;
    const interrupted = () => {
      if (!active) return;
      setConnected(false);
      setIssue('The room connection was interrupted. Rejoin or continue solo.');
      if (socket === conn.current) conn.current = null;
    };
    async function join() {
      try {
        const first = await api.get('/api/courts/' + room);
        if (!active) return;
        apply(first.data);
        const live = conn.current ?? ws.connect();
        socket = live;
        conn.current = live;
        live.onClose(interrupted);
        live.onError(interrupted);
        live.onMessage(msg => {
          if (
            active &&
            msg.type === 'entity.update' &&
            msg.payload?.entity_type === 'court' &&
            msg.payload.entity_id === room
          ) {
            apply(msg.payload.data);
          }
        });
        await live.ready;
        if (!active || !live.connectionId) return;
        const sub = session(room, live.connectionId);
        const response = await api.post('/api/subscriptions', sub);
        if (!active) {
          await api.post('/api/subscriptions/remove', sub);
          return;
        }
        setSlot(response.data.slot);
        apply(response.data.court);
        setConnected(true);
      } catch (err) {
        if (active) setIssue(failure(err));
      }
    }
    void join();
    return () => {
      active = false;
      if (socket?.connectionId) {
        void api
          .post('/api/subscriptions/remove', session(room, socket.connectionId))
          .catch(() => {
            socket?.disconnect();
            if (conn.current === socket) conn.current = null;
          });
      }
    };
  }, [room, retry]);

  function tone(n: number) {
    const ctx = audio.current;
    if (!ctx) return;
    const osc = ctx.createOscillator(),
      gain = ctx.createGain();
    osc.frequency.value = [330, 440, 494, 554, 659, 880][n];
    gain.gain.setValueAtTime(0.0001, ctx.currentTime);
    gain.gain.exponentialRampToValueAtTime(0.12, ctx.currentTime + 0.025);
    gain.gain.exponentialRampToValueAtTime(0.0001, ctx.currentTime + 0.87);
    osc.connect(gain).connect(ctx.destination);
    osc.start();
    osc.stop(ctx.currentTime + 0.9);
  }
  useEffect(() => {
    if (court.round > 0 && sound) tone(court.round);
  }, [court.round, sound]);

  async function update(point?: Point) {
    if (!room) {
      if (!point) setCourt(blank());
      else {
        const p = { ...point, slot };
        setCourt(old => ({
          rev: old.rev + 1,
          players: [p],
          round: old.round + Number(onRing(p, old.round)),
        }));
      }
      setTarget(null);
      return;
    }
    const connection = conn.current?.connectionId;
    if (!connection) return;
    setSaving(true);
    try {
      const result = await api.post('/api/move', {
        ...session(room, connection),
        round: court.round,
        point,
        replay: !point,
      });
      if (requested() === room) apply(result.data);
    } catch (err) {
      if (requested() === room) setIssue(failure(err));
    } finally {
      setTarget(null);
      setSaving(false);
    }
  }

  function move(point: Point) {
    if (locked || done || !me) return;
    const dest = clamp(point);
    setTarget(dest);
    window.clearTimeout(landing.current);
    const duration = Math.max(
      125,
      Math.hypot(dest.x - me.x, dest.y - me.y) * 300
    );
    landing.current = window.setTimeout(() => void update(dest), duration);
  }

  function walk(event: PointerEvent<HTMLCanvasElement>) {
    const rect = event.currentTarget.getBoundingClientRect();
    const x = (event.clientX - rect.left - box.cx) / box.rx;
    const y = (event.clientY - rect.top - box.cy) / box.ry;
    if (Math.hypot(x, y) <= 1.22) move({ x, y });
  }

  useEffect(() => {
    const key = (ev: KeyboardEvent) => {
      if (ev.key === 'Escape') setInvite(false);
      const dir = keys[ev.key.toLowerCase()];
      if (!dir || locked || ev.ctrlKey || ev.altKey || ev.metaKey) return;
      ev.preventDefault();
      const pos = target ?? me;
      if (pos) move({ x: pos.x + dir[0] * 0.105, y: pos.y + dir[1] * 0.105 });
    };
    window.addEventListener('keydown', key);
    return () => window.removeEventListener('keydown', key);
  });

  function together() {
    if (!room) {
      const id = Array.from(crypto.getRandomValues(new Uint8Array(16)), byte =>
        byte.toString(16).padStart(2, '0')
      ).join('');
      history.replaceState(
        null,
        '',
        location.pathname + location.search + '#court=' + id
      );
      setRoom(id);
    }
    setInvite(true);
    setCopy('Copy link');
  }

  function solo() {
    history.replaceState(null, '', location.pathname + location.search);
    setInvite(false);
    setRoom('');
  }

  async function copyLink() {
    try {
      await navigator.clipboard.writeText(url);
      setCopy('Copied');
    } catch {
      linkInput.current?.select();
      setCopy('Select & copy');
    }
  }

  return (
    <main>
      <canvas
        ref={canvas}
        onPointerDown={walk}
        aria-label="Rooftop practice court at sunset"
      />
      <header>
        <div className="brand">
          <svg
            viewBox="0 0 60 60"
            width="48"
            fill="none"
            stroke="currentColor"
            strokeWidth="2"
            aria-hidden="true"
          >
            <circle cx="30" cy="30" r="24" />
            <circle cx="30" cy="30" r="20" strokeDasharray="20 8" />
            <path
              d="M30 9 Q31 27 47 30 Q31 33 30 51 Q28 34 13 30 Q28 26 30 9Z"
              fill="currentColor"
            />
          </svg>
          <div>
            <span className="mark">Riverlight</span>
            <h1>Current Exchange</h1>
          </div>
        </div>
        <nav>
          <button
            title={sound ? 'Mute chimes' : 'Enable chimes'}
            className="icon"
            onClick={() => {
              if (!sound) {
                audio.current ??= new AudioContext();
                void audio.current.resume();
                tone(0);
              }
              setSound(!sound);
            }}
          >
            {sound ? <Volume2 /> : <VolumeX />}
          </button>
          {room && (
            <button
              className="icon"
              title="Leave room for solo practice"
              onClick={solo}
            >
              <LogOut />
            </button>
          )}
          <button className="gold" onClick={together}>
            <Users />
            {room ? 'Invite' : 'Play together'}
          </button>
        </nav>
      </header>

      {!done &&
        court.players.map(p => {
          const r = ring(p.slot, court.round);
          const Icon = symbols[p.slot];
          const set = onRing(p, court.round);
          const own = p.slot === slot;
          return (
            <button
              key={p.slot + '-' + court.round}
              className={'ring ' + (own ? 'mine ' : '') + (set ? 'set' : '')}
              aria-label={'Move to ' + names[p.slot] + ' ring'}
              disabled={!own || locked}
              onClick={() => move(r)}
              style={{
                left: box.cx + box.rx * r.x,
                top: box.cy + box.ry * r.y,
                color: colors[p.slot],
                width: Math.max(52, Math.min(98, box.rx * 0.2)),
              }}
            >
              <span>{set ? <Check /> : <Icon />}</span>
            </button>
          );
        })}
      <footer>
        <div className="identity">
          <MyIcon style={{ color: colors[slot] }} />
          <div>
            <span className="eyebrow">
              {room ? 'Shared room' : 'Solo practice'}
            </span>
            <strong>
              {names[slot]} {room ? ' · ' + court.players.length + '/4' : ''}
            </strong>
          </div>
        </div>
        <div className="guide" aria-live="polite">
          <div className="progress">
            {Array.from({ length: goal }, (_, i) => (
              <i key={i} className={i < court.round ? 'lit' : ''} />
            ))}
            <span>{court.round} / 5</span>
          </div>
          <p>
            {done
              ? 'Five rings in harmony'
              : alone
                ? 'Invite a partner to begin'
                : ready
                  ? 'Hold your ring for the team'
                  : room
                    ? 'Reach your ' + names[slot] + ' ring together'
                    : 'Tap the glowing ring to move'}
          </p>
        </div>
        <div className="controls">
          <span className="eyebrow">Move</span>
          <strong>WASD · Arrows · Tap</strong>
        </div>
      </footer>

      {(issue || invite || done || (room && !connected)) && (
        <div className="shade">
          <section role="dialog" aria-modal="true" aria-label="Court options">
            {issue ? (
              <>
                <h2>Room unavailable</h2>
                <p>{issue}</p>
                <button className="gold" onClick={() => setRetry(n => n + 1)}>
                  Rejoin
                </button>
                <button className="text" onClick={solo}>
                  Practice solo
                </button>
              </>
            ) : room && !connected ? (
              <>
                <h2>Joining the court…</h2>
                <button className="text" onClick={solo}>
                  Practice solo
                </button>
              </>
            ) : invite ? (
              <>
                <button
                  className="icon close"
                  aria-label="Close invite"
                  onClick={() => setInvite(false)}
                >
                  <X />
                </button>
                <span className="mark">Room for four</span>
                <h2>Bring a partner</h2>
                <p>
                  Anyone with this link can join. Each player lands on their own
                  symbol. Hold all rings together to advance.
                </p>
                <input
                  ref={linkInput}
                  readOnly
                  aria-label="Room link"
                  value={url}
                  onFocus={ev => ev.target.select()}
                />
                <button className="gold" onClick={copyLink}>
                  {copy === 'Copied' ? <Check /> : <Copy />}
                  {copy}
                </button>
                <button className="text" onClick={() => setInvite(false)}>
                  Return to court
                </button>
              </>
            ) : (
              <>
                <span className="mark">5 / 5 complete</span>
                <h2>{room ? 'In harmony' : 'A perfect flow'}</h2>
                <p>
                  {room
                    ? 'Your team lit all five rings together.'
                    : 'Five rings lit. Practice again or invite a friend to the roof.'}
                </p>
                <button
                  className="gold"
                  disabled={saving}
                  onClick={() => void update()}
                >
                  <RotateCcw />
                  Play again
                </button>
                <button className="text" onClick={room ? solo : together}>
                  {room ? 'Practice solo' : 'Play together'}
                </button>
              </>
            )}
          </section>
        </div>
      )}
    </main>
  );
}
export default App;
