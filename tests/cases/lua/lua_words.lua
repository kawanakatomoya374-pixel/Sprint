-- 32-bit words in loops: where a cut to 32 bits may be left out and where it may not; halves and remainders of 2
local bxor, band, bor, shl, shr, sar, rol, ror, bnot, tobit = bit.bxor, bit.band, bit.bor, bit.lshift, bit.rshift, bit.arshift, bit.rol, bit.ror, bit.bnot, bit.tobit

do
  local x = 2463534242
  for i = 1, 5000 do x = bxor(x, shl(x, 13)); x = bxor(x, sar(x, 17)); x = bxor(x, shl(x, 5)) end
  print(x)
  local y, s, neg = 1, 0, 0
  for i = 1, 5000 do
    y = bxor(y, shl(y, 13)); y = bxor(y, shr(y, 17)); y = bxor(y, shl(y, 5))
    if y < 0 then neg = neg + 1 end
    s = (s + y) % 1000003
  end
  print(y, s, neg)
end

do   -- the carried word is used as a number, compared, stored and indexed with
  local h, t, hits = 5381, {}, 0
  for i = 1, 4000 do
    h = bxor(shl(h, 5) + h, i % 256)
    h = tobit(h)
    if h > i then hits = hits + 1 end
    t[band(h, 63)] = h
  end
  local s = 0
  for i = 0, 63 do s = (s * 31 + (t[i] or 1)) % 1000003 end
  print(h, hits, s)
end

do
  local a, b, c = 1, 2, 3
  for i = 1, 3000 do
    a = rol(bxor(a, b), 7)
    b = bnot(bor(ror(b, 3), band(c, 0xff00ff)))
    c = tobit(c + sar(a, 2) - shr(b, 30))
  end
  print(a, b, c)
end

do   -- halves
  local steps, top = 0, 0
  for n = 1, 600 do
    local x = n
    while x ~= 1 do
      if x % 2 == 0 then x = x / 2 else x = 3 * x + 1 end
      steps = steps + 1
      if x > top then top = x end
    end
  end
  print(steps, top)
  local s = 0
  for i = -300, 300 do s = s + i / 4 + i % 2 + (i / 8) % 1 + i / 0.5 + 1 / (i / 2 + 0.25) end
  print(string.format("%.10f", s), -1 / 2 % 2, 7 / 2 % 2, 1 / (0 / 2), -7 / 0.125)
end

do   -- string.char of one byte, of two, of bad ones
  local char, t, s = string.char, {}, 0
  for i = 1, 2000 do
    t[#t % 32 + 1] = char(65 + i % 26)
    t[#t % 32 + 1] = string.char(i % 256)
    s = s + #char(i % 256, 65) + char(97, i % 200):byte(2) + #t
  end
  print(#table.concat(t), s, pcall(char, 256), pcall(char, -1), pcall(char, "x"))
  local ok, n = true, 0
  for i = 250, 260 do ok = pcall(string.char, i) if ok then n = n + 1 end end
  print(n, char("65"), char(66.0), char())
end
