const W = 640, H = 480;
function blur(src, dst, k) {
  for (let y = 2; y < H - 2; y++) for (let x = 2; x < W - 2; x++) {
    let s = 0.0;
    for (let dy = 0; dy < 5; dy++) for (let dx = 0; dx < 5; dx++) s += k[dy * 5 + dx] * src[(y + dy - 2) * W + x + dx - 2];
    dst[y * W + x] = s;
  }
}
const src = [], dst = [];
for (let i = 0; i < W * H; i++) { src.push((i * 31 % 255) * 1.0); dst.push(0.0); }
const k = []; let tot = 0.0;
for (let dy = 0; dy < 5; dy++) for (let dx = 0; dx < 5; dx++) { const v = 1.0 / (1 + (dy - 2) * (dy - 2) + (dx - 2) * (dx - 2)); k.push(v); tot += v; }
for (let i = 0; i < 25; i++) k[i] = k[i] / tot;
for (let r = 0; r < 2; r++) blur(src, dst, k);
let t = 0.0; for (let i = 0; i < W * H; i++) t += dst[i];
console.log(Math.floor(t));
