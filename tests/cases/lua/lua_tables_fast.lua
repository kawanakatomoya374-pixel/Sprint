-- list and record accesses in compiled code: the short paths and everything that has to leave them
local function drive(n, f) for i = 1, n do f(i) end end

-- append, pop, drop the first one, holes
do
  local q, head, s = {}, 1, 0
  for i = 1, 3000 do
    q[#q + 1] = i
    if i % 3 == 0 then s = s + q[head]; q[head] = nil; head = head + 1 end
  end
  print(#q > 0, head, s, q[head], q[head - 1], q[3000], q[3001])
  while q[#q] do s = s + 1; q[#q] = nil; if s > 1e7 then break end end
  local t = {}
  for i = 1, 500 do t[i] = i end
  for i = 1, 500, 7 do t[i] = nil end
  local c = 0
  for _ in pairs(t) do c = c + 1 end
  print(c, t[8], t[9])
end

-- metatables: __index / __newindex as table and function, rawset
do
  local log = 0
  local base = setmetatable({}, {__index = function(_, k) return k * 2 end})
  local p = setmetatable({}, {__index = base, __newindex = function(t, k, v) log = log + 1; rawset(t, k, v + 1) end})
  local s = 0
  for i = 1, 400 do
    s = s + p[i]
    p[i] = i
    s = s + p[i]
    p[i] = i
  end
  print(s, log, #p)
  local store = {}
  local w = setmetatable({}, {__newindex = store})
  for i = 1, 300 do w[i] = i; w.name = i end
  print(#w, #store, rawget(w, "name"), store.name)
end

-- clearing fields while walking a table
do
  local t = {}
  for i = 1, 200 do t["k" .. i] = i; t[i] = i end
  local s, n = 0, 0
  for k, v in pairs(t) do if v % 2 == 0 then t[k] = nil else t[k] = v * 2; s = s + v end n = n + 1 end
  local left = 0
  for _, v in pairs(t) do left = left + v end
  print(s, n, left)
end

-- new objects stored into old tables survive the collector
do
  local old = {list = {}, last = nil}
  for i = 1, 300 do old.list[i] = {i} end
  for r = 1, 40 do
    for i = 1, 300 do old.list[i] = {old.list[i][1] + 1, tostring(i)}; old.last = {r} end
  end
  local s = 0
  for i = 1, 300 do s = s + old.list[i][1] + #old.list[i][2] end
  print(s, old.last[1])
end

-- a function whose argument changes its type
do
  local function depth(v) if type(v) == "table" then local m = 0 for i = 1, #v do m = math.max(m, depth(v[i])) end return m + 1 end return 0 end
  local function get(v, k) return v[k] end
  local s = 0
  drive(400, function(i)
    s = s + depth({1, {2, "x", {i}}, "y"}) + depth(i) + depth("s")
    s = s + (get({a = i}, "a")) + (get("abc", "len"))("four")
  end)
  print(s)
end

-- pcall with no, one and many results, errors in between
do
  local function many(n) if n % 5 == 0 then error({code = n}) end if n % 5 == 1 then return end if n % 5 == 2 then return n end return n, nil, n * 2 end
  local a, b, c = 0, 0, 0
  for i = 1, 1000 do
    local ok, x, y, z = pcall(many, i)
    if not ok then a = a + x.code elseif x == nil then b = b + 1 else c = c + x + (z or 0) end
    if y ~= nil then print("wrong") end
  end
  print(a, b, c, select("#", pcall(many, 2)), select("#", pcall(many, 3)))
end

-- unpack: how many results are used, holes, ranges
do
  local s = 0
  local t, m, h = {1, 2, 3}, {1, "b", 2.5, true}, {1, nil, 3}
  for i = 1, 500 do
    local a, b, c, d = unpack(t)
    s = s + a + b + c + (d == nil and 1 or 0)
    local e, f, g, k = unpack(m)
    s = s + e + #f + g + (k and 1 or 0)
    local x, y, z = unpack(h, 1, 3)
    s = s + x + (y == nil and 1 or 0) + z
    local p, q = unpack(t, 2)
    local r = unpack(t, 4)
    s = s + p + q + (r == nil and 1 or 0)
    t[1] = i
  end
  print(s)
  local big = {}
  for i = 1, 40 do big[i] = i end
  print(select("#", unpack(big)), (select(40, unpack(big))), select("#", unpack({}, 1, 20)))
end

-- a counter made anew in every turn, changed by conditions of inner loops
do
  local W, H = 24, 24
  local g = {}
  for y = 1, H do g[y] = {} for x = 1, W do g[y][x] = (x * y) % 3 == 0 and 1 or 0 end end
  for _ = 1, 12 do
    local n = {}
    for y = 1, H do
      n[y] = {}
      for x = 1, W do
        local c = 0
        for dy = -1, 1 do for dx = -1, 1 do
          if dy ~= 0 or dx ~= 0 then local r = g[y + dy] if r and r[x + dx] == 1 then c = c + 1 end end
        end end
        n[y][x] = (c == 3 or (c == 2 and g[y][x] == 1)) and 1 or 0
      end
    end
    g = n
  end
  local h = 7
  for y = 1, H do for x = 1, W do h = (h * 31 + g[y][x]) % 1000003 end end
  print(h)
end
