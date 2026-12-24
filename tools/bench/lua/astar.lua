local floor = math.floor
local function push(h, n, c, v)
  n = n + 1
  h[n] = {c, v}
  local i = n
  while i > 1 do
    local p = floor(i / 2)
    if h[p][1] <= h[i][1] then break end
    h[p], h[i] = h[i], h[p]
    i = p
  end
  return n
end
local function pop(h, n)
  local top, last = h[1], h[n]
  h[n] = nil
  n = n - 1
  if n > 0 then
    h[1] = last
    local i = 1
    while true do
      local l = 2 * i
      if l > n then break end
      if l + 1 <= n and h[l + 1][1] < h[l][1] then l = l + 1 end
      if h[i][1] <= h[l][1] then break end
      h[l], h[i] = h[i], h[l]
      i = l
    end
  end
  return top, n
end
local function run()
  local w, wall = 60, {}
  for y = 0, w - 1 do for x = 0, w - 1 do wall[y * w + x] = (x * 7 + y * 13 + x * y) % 5 == 0 end end
  wall[0] = false
  wall[w * w - 1] = false
  local total = 0
  for r = 1, 200 do
    local dist, h, n = {}, {}, 0
    for i = 0, w * w - 1 do dist[i] = 1000000 end
    dist[0] = 0
    n = push(h, n, 0, 0)
    while n > 0 do
      local e
      e, n = pop(h, n)
      local c = e[2]
      if c == w * w - 1 then break end
      local x, y, g = c % w, floor(c / w), dist[c] + 1
      for d = 0, 3 do
        local nx = x + (d == 0 and 1 or (d == 1 and -1 or 0))
        local ny = y + (d == 2 and 1 or (d == 3 and -1 or 0))
        if not (nx < 0 or ny < 0 or nx >= w or ny >= w) then
          local m = ny * w + nx
          if not (wall[m] or g >= dist[m]) then
            dist[m] = g
            n = push(h, n, g + (w - 1 - nx) + (w - 1 - ny), m)
          end
        end
      end
    end
    total = total + dist[w * w - 1]
  end
  print(total)
end
run()
