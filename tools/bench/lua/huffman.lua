local function push(h, w, id)
  h[#h + 1] = {w, id}
  local i = #h - 1
  while i > 0 do
    local p = math.floor((i - 1) / 2)
    if h[p + 1][1] <= h[i + 1][1] then break end
    h[p + 1], h[i + 1] = h[i + 1], h[p + 1]
    i = p
  end
end
local function pop(h)
  local top = h[1]
  local last = table.remove(h)
  local n = #h
  if n > 0 then
    h[1] = last
    local i = 0
    while true do
      local c = i * 2 + 1
      if c >= n then break end
      if c + 1 < n and h[c + 2][1] < h[c + 1][1] then c = c + 1 end
      if h[i + 1][1] <= h[c + 1][1] then break end
      h[i + 1], h[c + 1] = h[c + 1], h[i + 1]
      i = c
    end
  end
  return top
end
local seed, total = 3, 0
for rep = 1, 2000 do
  local h = {}
  for s = 0, 255 do seed = (seed * 16807) % 2147483647; push(h, seed % 10000 + 1, s) end
  local cost, id = 0, 256
  while #h > 1 do
    local a, b = pop(h), pop(h)
    cost = cost + a[1] + b[1]
    push(h, a[1] + b[1], id)
    id = id + 1
  end
  total = total + cost
end
print(total)
