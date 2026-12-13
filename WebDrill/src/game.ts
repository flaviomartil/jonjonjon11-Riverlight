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

export const colors = ['#67ffdf', '#ffc461', '#ff90b8', '#b8a4ff'];
export const names = ['Jade', 'Amber', 'Rose', 'Iris'];
export const blank = (): Court => ({ rev: -1, round: 0, players: [start(0)] });

export function clamp(p: Point) {
  const size = Math.max(1, Math.hypot(p.x, p.y));
  return { x: p.x / size, y: p.y / size };
}

export function geometry(width: number, height: number) {
  const rx = Math.min(width * 0.418, height * 0.74);
  return {
    cx: width * 0.5,
    cy: height * 0.605,
    rx,
    ry: Math.min(height * 0.245, rx * 0.76),
  };
}
