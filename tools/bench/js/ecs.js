function move(pos, vel, dt) {
  for (const [id, p] of pos) { const v = vel.get(id); if (v !== undefined) { p.x += v.x * dt; p.y += v.y * dt; } }
}
function bounce(pos, vel) {
  for (const [id, p] of pos) {
    const v = vel.get(id);
    if (v !== undefined) {
      if (p.x < 0.0 || p.x > 100.0) v.x = -v.x;
      if (p.y < 0.0 || p.y > 100.0) v.y = -v.y;
    }
  }
}
function run() {
  const pos = new Map(), vel = new Map();
  for (let i = 0; i < 500; i++) {
    pos.set(i, { x: i % 100 * 1.0, y: i % 77 * 1.0 });
    if (i % 3 !== 0) vel.set(i, { x: (i % 5 - 2) * 1.0, y: (i % 3 - 1) * 2.0 });
  }
  for (let t = 0; t < 6000; t++) { move(pos, vel, 0.5); bounce(pos, vel); }
  let s = 0.0;
  for (const p of pos.values()) s += p.x + p.y;
  console.log(s);
}
run();
