class P {
  constructor(x, y, vx, vy) { this.x = x; this.y = y; this.vx = vx; this.vy = vy; }
  step(dt) {
    this.x += this.vx * dt; this.y += this.vy * dt;
    if (this.x < 0.0 || this.x > 100.0) this.vx = 0.0 - this.vx;
    if (this.y < 0.0 || this.y > 100.0) this.vy = 0.0 - this.vy;
  }
}
function main() {
  const ps = [];
  let seed = 41;
  for (let i = 0; i < 5000; i++) {
    seed = (seed * 16807) % 2147483647;
    const a = (seed % 1000) / 10.0;
    seed = (seed * 16807) % 2147483647;
    const b = (seed % 1000) / 10.0;
    ps.push(new P(a, b, (seed % 7) - 3.0, (seed % 5) - 2.0));
  }
  for (let r = 0; r < 600; r++) for (const p of ps) p.step(0.1);
  let sx = 0.0, sy = 0.0;
  for (const p of ps) { sx += p.x; sy += p.y; }
  console.log(Math.trunc(sx * 100), Math.trunc(sy * 100));
}
main();
