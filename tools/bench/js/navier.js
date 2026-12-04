const N = 96, SZ = (N + 2) * (N + 2);
function lin_solve(x, x0, a, c) {
  const inv = 1.0 / c;
  for (let k = 0; k < 20; k++)
    for (let j = 1; j <= N; j++) {
      const row = j * (N + 2);
      for (let i = 1; i <= N; i++) { const p = row + i; x[p] = (x0[p] + a * (x[p - 1] + x[p + 1] + x[p - N - 2] + x[p + N + 2])) * inv; }
    }
}
const x = new Array(SZ).fill(0.0), x0 = [];
for (let i = 0; i < SZ; i++) x0.push(((i * 7) % 13) * 0.1);
for (let s = 0; s < 12; s++) lin_solve(x, x0, 0.2, 1.8);
let t = 0.0; for (let i = 0; i < SZ; i++) t += x[i];
console.log(Math.floor(t * 1000));
