import { colors, geometry } from './game';
import type { Player } from './game';

type Context = CanvasRenderingContext2D;
type Paint = string | CanvasGradient;
const tau = 2 * Math.PI;

function oval(
  c: Context,
  x: number,
  y: number,
  a: number,
  b: number,
  color: Paint,
  stroke = 0
) {
  c.beginPath();
  c.ellipse(x, y, a, b, 0, 0, tau);
  if (stroke) {
    c.strokeStyle = color;
    c.lineWidth = stroke;
    c.stroke();
  } else {
    c.fillStyle = color;
    c.fill();
  }
}

function path(c: Context, color: Paint, points: number[], stroke = 0) {
  c.beginPath();
  c.moveTo(points[0], points[1]);
  for (let i = 2; i < points.length; i += 2) c.lineTo(points[i], points[i + 1]);
  if (stroke) {
    c.lineWidth = stroke;
    c.strokeStyle = color;
    c.stroke();
  } else {
    c.fillStyle = color;
    c.fill();
  }
}

function glow(c: Context, x: number, y: number, radius: number, color: string) {
  const paint = c.createRadialGradient(x, y, 0, x, y, radius);
  paint.addColorStop(0, color);
  paint.addColorStop(1, color.slice(0, 7) + '00');
  oval(c, x, y, radius, radius, paint);
}

// Deterministic skyline. Only repaint this layer when the viewport changes.
export function backdrop(
  canvas: HTMLCanvasElement,
  w: number,
  h: number,
  dpi: number
) {
  canvas.width = w * dpi;
  canvas.height = h * dpi;
  const c = canvas.getContext('2d')!;
  c.scale(dpi, dpi);
  let seed = 913;
  const rand = () => {
    seed = (seed * 16807) % 2147483647;
    return seed / 2147483647;
  };
  const { cx, cy, rx, ry } = geometry(w, h);
  const sky = c.createLinearGradient(0, 0, 0, h);
  [
    '#051027',
    '#16254c',
    '#574274',
    '#dd7382',
    '#ffb084',
    '#805681',
    '#19305a',
    '#08172c',
    '#061427',
    '#04101e',
    '#030b18',
  ].forEach((col, i) => sky.addColorStop(i / 10, col));
  c.fillStyle = sky;
  c.fillRect(0, 0, w, h);
  for (let i = 0; i < 400; i++) {
    const x = rand() * w,
      y = rand() * h * 0.31;
    oval(c, x, y, rand() + 0.1, 0.8, '#fff2d1bb');
    if (i % 25 === 0) {
      path(c, '#ffffea99', [x, y - 3, x, y + 3], 0.7);
      path(c, '#ffffea99', [x - 3, y, x + 3, y], 0.7);
    }
  }
  const moon = Math.min(rx * 0.2, h * 0.093);
  const sy = h * 0.269;
  glow(c, cx, sy, moon * 3, '#ffaf69a8');
  const light = c.createLinearGradient(0, sy - moon, 0, sy + moon);
  light.addColorStop(0, '#fff9d1');
  light.addColorStop(1, '#ffad73');
  oval(c, cx, sy, moon, moon, light);
  oval(c, cx, sy, moon * 1.14, moon * 1.14, '#ffe5be55', 0.8);
  for (let i = 0; i < 60; i++) {
    const x = rand() * w,
      y = (0.197 + rand() * 0.185) * h;
    const dx = 15 + rand() * w * 0.15;
    path(c, i % 2 ? '#ffd6b835' : '#ffa09670', [
      x - dx,
      y + 2,
      x - dx * 0.3,
      y - 2,
      x + dx,
      y,
    ]);
  }
  for (let z = 0; z < 3; z++) {
    const y = h * (0.361 + z * 0.042);
    const pts = [-10, h];
    for (let x = -10; x < w + 20; x += 12) {
      pts.push(
        x,
        y -
          (0.042 * rand() +
            Math.abs(x / w - 0.5) * (0.07 + 0.06 * Math.sin(x / 37 + z))) *
            h
      );
    }
    path(c, ['#965878', '#674168', '#3f345e'][z], [...pts, w + 20, h]);
  }
  // The city rises on each side of a central valley of light.
  for (let z = 0; z < 4; z++) {
    const base = (0.417 + z * 0.066) * h;
    let x = -10;
    while (x < w) {
      const width = (9 + rand() * 23) * (1 + z * 0.41);
      const outer = Math.abs(x / w - 0.5) * 2;
      const height =
        (0.035 + rand() * 0.08 + Math.pow(outer, 1.6) * rand() * 0.26) * h;
      const y = base - height;
      const tower = ['#83517d', '#533c70', '#292e5a', '#111e39'][z];
      c.fillStyle = tower;
      c.fillRect(x, y, width, h);
      c.fillStyle = '#090e2f55';
      c.fillRect(x + width * 0.7, y, width * 0.3, height);
      const neon = ['#76f7fa', '#ffb2af', '#ffd488', '#9e98ef'][
        Math.floor(rand() * 4)
      ];
      if (rand() > 0.56) {
        c.fillStyle = tower;
        c.fillRect(x + width * 0.16, y - 10, width * 0.55, 11);
        c.fillRect(x + width * 0.3, y - 28, 2, 22);
        oval(c, x + width * 0.3, y - 28, 1.4, 1.4, neon);
      }
      c.fillStyle = neon + 'bb';
      for (let px = x + 3; px < x + width - 3; px += 5) {
        for (let py = y + 4; py < base; py += 6) {
          if (rand() > 0.74) c.fillRect(px, py, 2, 2);
        }
      }
      if (rand() > 0.6) {
        c.fillStyle = neon;
        c.fillRect(x + width * 0.73, y, 1.4, height * 0.57);
        c.fillRect(x, y, width * 0.75, 1.2);
        glow(c, x + width * 0.73, y, 19, neon + '57');
      }
      x += width + rand() * 4;
    }
  }
  // A pair of upturned roofs with lanterns on the midground terraces.
  for (const side of [-1, 1]) {
    c.save();
    c.translate(cx + side * rx * 0.83, h * 0.414);
    c.scale(rx / 460, Math.min(h / 720, rx / 410));
    path(c, '#101732', [0, 0, 0, -147], 2);
    oval(c, 0, -146, 2, 2, '#ffd996');
    for (let i = 0; i < 3; i++) {
      const a = 30 + i * 13,
        y = -116 + i * 28;
      c.fillStyle = '#1b1933';
      c.fillRect(-a * 0.57, y, a * 1.14, 70);
      for (let j = -2; j <= 2; j++) {
        c.fillStyle = '#ff9969';
        c.fillRect(j * a * 0.19 - 2, y + 6, 4, 13);
      }
      path(c, '#16152f', [
        -a,
        y - 8,
        -a * 0.71,
        y - 5,
        0,
        y - 21,
        a * 0.71,
        y - 5,
        a,
        y - 8,
        a * 0.7,
        y + 3,
        -a * 0.7,
        y + 3,
      ]);
      path(
        c,
        '#fab383',
        [-a, y - 8, -a * 0.7, y + 2, a * 0.7, y + 2, a, y - 8],
        1
      );
    }
    c.restore();
  }
  const veil = c.createLinearGradient(0, h * 0.32, 0, h);
  veil.addColorStop(0, '#18275500');
  veil.addColorStop(0.29, '#153051ab');
  veil.addColorStop(0.65, '#061425e8');
  veil.addColorStop(1, '#030a17');
  c.fillStyle = veil;
  c.fillRect(0, h * 0.32, w, h * 0.68);

  // Flowering boughs. Their limbs leave the playable ellipse unobstructed.
  for (const side of [-1, 1]) {
    c.save();
    c.translate(side < 0 ? w : 0, h * 0.38);
    c.scale(side, 1);
    function branch(
      x: number,
      y: number,
      dx: number,
      dy: number,
      level: number
    ) {
      const a = x + dx,
        b = y + dy;
      path(
        c,
        '#201534',
        [x, y, x + dx * 0.35, y + dy * 0.72, a, b],
        level ** 2 * 0.65
      );
      if (level < 4) {
        for (let i = 0; i < 24; i++) {
          const xx = a + (rand() - 0.5) * 42;
          const yy = b + (rand() - 0.5) * 24;
          const sz = 1 + rand() * 6;
          oval(
            c,
            xx,
            yy,
            sz,
            sz * 0.7,
            ['#653356', '#9b3968', '#d35483', '#f97c96', '#ffb7b4'][
              Math.floor(rand() * 5)
            ]
          );
        }
      }
      if (level > 1) {
        branch(a, b, dx * 0.7, dy * 0.78 + 8, level - 1);
        branch(a, b, dx * 0.65, dy * 0.42 - 9, level - 1);
      }
    }
    branch(-20, 20, w * 0.062 + 7, -h * 0.106, 5);
    branch(-20, -h * 0.11, w * 0.07, -h * 0.047, 4);
    c.restore();
  }
  // Suspended basalt court with tapered masonry and concentric inlaid brass.
  const disk = (s: number, dy: number, color: Paint, line = 0) =>
    oval(c, cx, cy + dy, rx * s, ry * s, color, line);
  disk(1.15, 46, '#06101f');
  disk(1.15, 28, '#13596b');
  disk(1.15, 26, '#63e4d6');
  disk(1.15, 24, '#0c1d32');
  for (let i = 0; i < 48; i++) {
    const a = (i * tau) / 48;
    const x = cx + rx * 1.15 * Math.cos(a),
      y = cy + ry * 1.15 * Math.sin(a);
    path(c, '#06101e', [x, y, x, y + 44], 3);
  }
  const ground = c.createLinearGradient(0, cy - ry * 1.2, 0, cy + ry * 1.2);
  ground.addColorStop(0, '#47667c');
  ground.addColorStop(0.22, '#26455d');
  ground.addColorStop(1, '#0b1d33');
  disk(1.15, 0, ground);
  for (let i = 0; i < 40; i++) {
    for (let j = 1; j <= 4; j++) {
      const s = [0, 0.13, 0.42, 0.7, 1.013, 1.15];
      const a = ((i + (j % 2) * 0.5) * tau) / 40;
      const b = a + tau / 40;
      const xy = (r: number, t: number) => [
        cx + rx * r * Math.cos(t),
        cy + ry * r * Math.sin(t),
      ];
      path(c, rand() < 0.5 ? '#60858f14' : '#0410231c', [
        ...xy(s[j], a),
        ...xy(s[j], b),
        ...xy(s[j + 1], b),
        ...xy(s[j + 1], a),
      ]);
      path(c, '#041f34a8', [...xy(s[j], a), ...xy(s[j + 1], a)], 1.2);
    }
  }
  for (const s of [0.13, 0.42, 0.7, 1.01, 1.15]) disk(s, 0, '#081734b0', 2);
  for (const s of [0.13, 0.16, 0.98, 1.07, 1.14]) disk(s, 0, '#e2b987ac', 1);
  c.shadowColor = '#14fef4';
  c.shadowBlur = 10;
  disk(1.025, 0, '#6dfbe6', 2.2);
  disk(0.435, 0, '#5bc7cc77', 1.2);
  for (let j = 0; j < 36; j++) {
    const a = (j * tau) / 36;
    const s = j % 3 ? 1.11 : 1.04;
    path(
      c,
      j % 3 ? '#efc692' : '#79faf1',
      [
        cx + rx * s * Math.cos(a),
        cy + ry * s * Math.sin(a),
        cx + rx * 1.145 * Math.cos(a),
        cy + ry * 1.145 * Math.sin(a),
      ],
      j % 3 ? 1 : 2.5
    );
  }
  c.shadowBlur = 0;
  for (let i = 0; i < 8; i++) {
    const a = (i * tau) / 8;
    const xy = (t: number, s: number) => [
      cx + rx * s * Math.cos(t),
      cy + ry * s * Math.sin(t),
    ];
    path(c, '#d6bd8777', [
      ...xy(a, 0.04),
      ...xy(a + 0.28, 0.09),
      ...xy(a, 0.148),
      ...xy(a - 0.28, 0.09),
    ]);
  }
  // Lanterns at the four corners of the circular path.
  for (const a of [-2.57, -0.57, 0.57, 2.57]) {
    const x = cx + rx * 1.092 * Math.cos(a),
      y = cy + ry * 1.092 * Math.sin(a);
    const u = Math.max(0.54, Math.min(1, rx / 440));
    c.save();
    c.translate(x, y);
    c.scale(u, u);
    c.fillStyle = '#0c1226';
    c.fillRect(-10, -41, 20, 41);
    c.fillRect(-14, -6, 28, 8);
    c.fillStyle = '#ffd898';
    c.fillRect(-7, -37, 14, 24);
    path(c, '#18172f', [-18, -39, 0, -52, 18, -39]);
    glow(c, 0, -26, 35, '#ff994cb8');
    c.restore();
  }
}

function figure(
  c: Context,
  x: number,
  y: number,
  scale: number,
  slot: number,
  stride: number,
  flip: number
) {
  c.save();
  c.translate(x, y);
  c.scale(scale * flip, scale);
  const accent = colors[slot];
  oval(c, 0, 0, 19, 5, '#050d1f80');
  oval(c, 0, 0, 17, 5, accent, 1.7);
  c.translate(0, -Math.abs(stride) * 3);
  path(c, accent, [
    -1,
    -31,
    -17,
    -30 + stride * 4,
    -28,
    -35,
    -25,
    -28,
    -38,
    -26,
    -19,
    -25 + stride * 4,
    -1,
    -27,
  ]);
  c.lineCap = 'round';
  for (const f of [-1, 1]) {
    const step = stride * f * 7;
    path(c, '#0a1228', [f * 4, -19, f * 6 + step, -10, f * 7 - step, -3], 8);
    path(c, '#e9e5d2', [f * 7 - step, -3, f * 7 - step + 4, -3], 3);
  }
  path(c, '#081125', [-10, -32, 0, -36, 10, -32, 8, -20, 12, -13, -10, -14]);
  path(c, '#f7e5cc', [-10, -32, 0, -36, 9, -32, -4, -21, -8, -21]);
  path(c, accent, [-7, -32, 5, -22, 9, -32, 6, -20, -8, -20], 2.3);
  for (const f of [-1, 1]) {
    const dx = f * (10 + stride * 5);
    path(
      c,
      '#f9e8cb',
      [f * 8, -29, dx, -23, dx + f * 3, -19 - stride * f * 6],
      6
    );
    oval(c, dx + f * 3, -18 - stride * f * 6, 2.8, 3, '#bd795e');
  }
  oval(c, 0, -41, 9.8, 10.6, '#0c0f21');
  oval(c, -4, -50, 5.8, 5.6, '#0c0f21');
  oval(c, 3, -39, 6.5, 6.2, ['#ba7660', '#e3ab7c', '#915348', '#db8d6c'][slot]);
  oval(c, 6, -40, 1, 1.5, '#160e25');
  path(c, accent, [-10, -43, 0, -45, 9, -44], 2.8);
  c.restore();
}

type Sprite = Player & { flip: number };

export function drawFrame(
  canvas: HTMLCanvasElement,
  layer: HTMLCanvasElement,
  sprites: Map<number, Sprite>,
  players: Player[],
  dt: number,
  t: number,
  quiet: boolean
) {
  const c = canvas.getContext('2d')!;
  const w = canvas.clientWidth,
    h = canvas.clientHeight;
  if (!w || !h) return;
  const { cx, cy, rx, ry } = geometry(w, h);
  c.setTransform(canvas.width / w, 0, 0, canvas.height / h, 0, 0);
  c.drawImage(layer, 0, 0, w, h);
  for (const id of sprites.keys())
    if (!players.some(p => p.slot === id)) sprites.delete(id);
  for (const p of [...players].sort((a, b) => a.y - b.y)) {
    const s = sprites.get(p.slot) ?? { ...p, flip: 1 };
    const dist = Math.hypot(p.x - s.x, p.y - s.y);
    const k = quiet ? 1 : Math.min(1, (dt * 3.35) / (dist || 1));
    if (Math.abs(p.x - s.x) > 0.01) s.flip = p.x > s.x ? 1 : -1;
    s.x += (p.x - s.x) * k;
    s.y += (p.y - s.y) * k;
    sprites.set(p.slot, s);
    const x = cx + s.x * rx,
      y = cy + s.y * ry;
    const size = Math.max(0.83, Math.min(1.54, ry / 138)) * (1 + s.y * 0.12);
    figure(
      c,
      x,
      y,
      size,
      p.slot,
      dist > 0.003 && !quiet ? Math.sin(t * 22) : 0,
      s.flip
    );
  }
  for (let i = 0; i < 42; i++) {
    const x = ((i * 147.42 + t * 23) % (w + 80)) - 40 + Math.sin(t + i) * 18;
    const y = ((i * 97.21 + t * 31) % (h + 20)) - 10;
    c.save();
    c.translate(x, y);
    c.rotate(i + t);
    oval(c, 0, 0, 1.5 + (i % 4), 1.4, '#ffa9c2bf');
    c.restore();
  }
}
