function rc4_init(S, key) {
  for (let i = 0; i < 256; i++) S[i] = i;
  let j = 0;
  for (let i = 0; i < 256; i++) { j = (j + S[i] + key[i % key.length]) & 255; const t = S[i]; S[i] = S[j]; S[j] = t; }
}
function rc4_run(S, n) {
  let i = 0, j = 0, acc = 0;
  for (let k = 0; k < n; k++) {
    i = (i + 1) & 255; j = (j + S[i]) & 255;
    const t = S[i]; S[i] = S[j]; S[j] = t;
    acc = (acc * 31 + S[(S[i] + S[j]) & 255]) & 16777215;
  }
  return acc;
}
const S = new Array(256).fill(0), key = [11, 22, 33, 44, 55, 66, 77, 88];
let total = 0;
for (let r = 0; r < 40; r++) { rc4_init(S, key); total = (total + rc4_run(S, 200000)) & 16777215; }
console.log(total);
