local st, n, seed, s = {}, 0, 1, 0
for i=1,3000000 do
  seed = (seed*75+74) % 65537
  if seed % 3 ~= 0 then n = n + 1 st[n] = seed
  elseif n > 0 then s = s + st[n] n = n - 1 end
end
print(s, n)
