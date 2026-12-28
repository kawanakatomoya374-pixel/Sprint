function solve(n, row, cols, d1, d2) {
  if (row === n) return 1;
  let c = 0;
  for (let col = 0; col < n; col++) {
    if (cols[col] === 0 && d1[row + col] === 0 && d2[row - col + n] === 0) {
      cols[col] = 1; d1[row + col] = 1; d2[row - col + n] = 1;
      c += solve(n, row + 1, cols, d1, d2);
      cols[col] = 0; d1[row + col] = 0; d2[row - col + n] = 0;
    }
  }
  return c;
}
const n = 12;
console.log(solve(n, 0, new Array(n).fill(0), new Array(2 * n).fill(0), new Array(2 * n + 1).fill(0)));
