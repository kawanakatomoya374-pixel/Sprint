function fannkuch(n) {
  const perm1 = [];
  for (let i = 0; i < n; i++) perm1.push(i);
  const perm = new Array(n).fill(0), count = new Array(n).fill(0);
  let maxFlips = 0, checksum = 0, nperm = 0, r = n;
  for (;;) {
    while (r !== 1) { count[r - 1] = r; r--; }
    for (let i = 0; i < n; i++) perm[i] = perm1[i];
    let flips = 0, k = perm[0];
    while (k !== 0) {
      for (let i = 0, j = k; i < j; i++, j--) { const t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
      flips++;
      k = perm[0];
    }
    if (flips > maxFlips) maxFlips = flips;
    if (nperm % 2 === 0) checksum += flips; else checksum -= flips;
    for (;;) {
      if (r === n) { console.log(checksum); return maxFlips; }
      const p0 = perm1[0];
      for (let i = 0; i < r; i++) perm1[i] = perm1[i + 1];
      perm1[r] = p0;
      count[r]--;
      if (count[r] > 0) break;
      r++;
    }
    nperm++;
  }
}
console.log(fannkuch(10));
