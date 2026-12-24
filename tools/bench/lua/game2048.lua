local function slide(b, at, step)
  local out, n, last, score = {0, 0, 0, 0}, 0, 0, 0
  for i = 0, 3 do
    local v = b[at + i * step]
    if v ~= 0 then
      if v == last then out[n] = v * 2; score = score + v * 2; last = 0
      else n = n + 1; out[n] = v; last = v end
    end
  end
  for i = 0, 3 do b[at + i * step] = out[i + 1] end
  return score
end
local seed, score = 7, 0
for game = 1, 2000 do
  local b = {}
  for i = 0, 15 do b[i] = 0 end
  for turn = 0, 199 do
    local empty = {}
    for i = 0, 15 do if b[i] == 0 then empty[#empty + 1] = i end end
    if #empty == 0 then break end
    seed = (seed * 16807) % 2147483647
    b[empty[seed % #empty + 1]] = 2
    local d = turn % 4
    for r = 0, 3 do
      if d == 0 then score = score + slide(b, r * 4, 1)
      elseif d == 1 then score = score + slide(b, r, 4)
      elseif d == 2 then score = score + slide(b, r * 4 + 3, -1)
      else score = score + slide(b, r + 12, -4) end
    end
  end
end
print(score)
