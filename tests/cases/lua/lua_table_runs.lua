-- table reads and writes whose checks move to the loop's entry
local out = {}
local function p(...) local t = {...} for i = 1, select("#", ...) do t[i] = tostring(t[i]) end out[#out + 1] = table.concat(t, " ") end
local function fill(a, n, f) local t = {} for i = a, n do t[i] = f and f(i) or i end return t end
local function sum(t) local ks, s = 0, 0 for k, v in pairs(t) do ks = ks + (type(k) == "number" and k or 1000) s = s + (type(v) == "number" and v or 7) end return ks .. ":" .. s end

do -- up, down, steps
  local t = fill(1, 500) local s = 0
  for i = 1, 500 do s = s + t[i] end p("up", s)
  s = 0 for i = 500, 1, -1 do s = s * 3 % 1000003 + t[i] end p("down", s)
  s = 0 for i = 1, 500, 3 do s = s + t[i] end p("step3", s)
  s = 0 for i = 500, 1, -7 do s = s + t[i] end p("step-7", s)
  local i = 1 s = 0 while i <= 500 do s = s + t[i] i = i + 2 end p("while", s)
end
do -- neighbours
  local t = fill(0, 401) local u = {}
  for i = 1, 400 do u[i] = t[i - 1] + t[i + 1] * 2 - t[i] end p("nb", sum(u))
  for i = 1, 400 do t[i] = t[i - 1] + 1 end p("carry", sum(t))
  for i = 400, 1, -1 do t[i] = t[i + 1] + 2 end p("carry down", sum(t))
end
do -- past the end
  local t = fill(1, 100) local n, m = 0, 0
  for r = 1, 5 do for i = 1, 130 do if t[i] == nil then n = n + 1 else m = m + t[i] end end end p("past", n, m)
  for r = 1, 3 do for i = -20, 100 do if t[i] then m = m + 1 else n = n + 1 end end end p("before", n, m)
  local ok, e = pcall(function() local s = 0 for i = 1, 200 do s = s + t[i] end return s end)
  p("err", ok, (tostring(e):gsub("^.-:%d+: ", "")))
end
do -- grows, gets other keys, holes, nil stores, shrinks
  local t = fill(1, 50) for i = 1, 400 do t[i + 50] = t[i] + 1 end p("grow", #t, sum(t))
  t = fill(1, 300) local s = 0
  for i = 1, 300 do if i == 150 then t.x = 5 end s = s + t[i] end p("string key", s, t.x, #t)
  t = fill(1, 300) s = 0
  for i = 1, 300 do if i == 100 then t[1000] = 1 end if i == 200 then t[1000] = nil end s = s + t[i] end p("far key", s, #t)
  t = fill(1, 300) s = 0
  for i = 1, 300 do if i == 120 then t[200] = nil end s = s + (t[i] or 100000) end p("hole", s)
  t = fill(1, 300) s = 0
  for i = 1, 300 do s = s + (t[i] or 0) t[301 - i] = nil end p("eaten", s, next(t))
  t = fill(1, 300) s = 0
  for i = 1, 300 do s = s + #t if i % 2 == 0 then t[#t] = nil end end p("shrink", s, #t)
end
do -- two names of one table
  local function f(a, b) for i = 2, 200 do a[i] = b[i - 1] + 1 end return sum(a) end
  local t = fill(1, 200, function() return 5 end) p("alias", f(t, t), f(fill(1, 200), t))
  local function g(a, b) local s = 0 for i = 1, 200 do a[i] = i if i == 77 then b.z = 1 end s = s + b[i] end return s end
  p("alias2", g(t, t), t.z)
end
do -- first keys
  for _, first in ipairs{0, 1, 2, 7, 100, 101, 5000, -3} do
    local t = {} for i = first, first + 60 do t[i] = i end
    local s = 0 for r = 1, 5 do for i = first, first + 60 do s = s + t[i] end end
    for i = first - 2, first + 62 do if t[i] == nil then s = s + 0.5 end end
    for i = first, first + 60 do t[i] = t[i] * 2 end
    p("first", first, s, sum(t))
  end
  local t = fill(5, 80) for i = 4, 1, -1 do t[i] = i end local s = 0 for i = 1, 80 do s = s + t[i] end p("filled down", s, #t)
end
do -- cleared and filled again; queues
  local t = {} local s = 0
  for r = 1, 20 do for i = 1, 40 do t[i] = i * r end for i = 1, 40 do s = s + t[i] end for i = 40, 1, -1 do t[i] = nil end s = s + #t end
  p("refill", s, next(t))
  for r = 1, 20 do local o = r % 3 for i = o, 40 do t[i] = i * r end for i = o, 40 do s = s + t[i] end for i = o, 40 do t[i] = nil end end
  p("refill2", s, next(t))
  local q, h = {}, 0 for i = 1, 30 do q[i] = i end
  for i = 1, 600 do local v = table.remove(q, 1) h = (h * 7 + v) % 100003 q[#q + 1] = v + i end p("queue", h, #q)
  local st, d = {}, 0 for i = 1, 600 do if i % 3 ~= 0 then st[#st + 1] = i else d = d + table.remove(st) end end p("stack", d, #st)
  for i = 1, 300 do table.insert(st, 1 + i % 50, i) end p("insert", #st, sum(st))
end
do -- predicated stores and settled conditions
  local t = fill(1, 300, function(i) return i * 37 % 101 end) local hi, c = 0, 0
  for i = 1, 300 do if t[i] > 50 then t[i] = 50 end if t[i] > hi then hi = t[i] end end p("clamp", hi, sum(t))
  for y = 1, 20 do for x = 1, 20 do local n = 0
    for dy = -1, 1 do for dx = -1, 1 do if dy ~= 0 or dx ~= 0 then local k = (y + dy) * 15 + x + dx if t[k] and t[k] == 50 then n = n + 1 end end end end
    c = (c * 5 + n) % 1000003 end end p("around", c)
  local none = nil for i = 1, 300 do if none then c = c + 1 end if t then c = c + 2 end end p("settled", c)
end
do -- inner loops with bounds of their own
  local t = fill(1, 60, function(i) return i * 7919 % 61 end)
  for i = 60, 2, -1 do for j = 1, i - 1 do if t[j] > t[j + 1] then t[j], t[j + 1] = t[j + 1], t[j] end end end p("bubble", table.concat(t, ","))
  local m = {} for i = 1, 20 do m[i] = fill(1, 20 + i % 3, function(j) return i * j % 13 end) end
  local s = 0 for r = 1, 4 do for i = 1, 20 do local row = m[i] for j = 1, #row do s = s + row[j] end end end p("rows", s)
  for i = 1, 20 do for j = 1, i do m[i][j], m[j][i] = m[j][i], m[i][j] end end
  s = 0 for i = 1, 20 do for j = 1, 20 do s = (s * 3 + m[i][j]) % 1000003 end end p("transpose", s)
end
do -- changing kinds of values
  local t = fill(1, 300) t[250] = 2.5 local s = 0 for i = 1, 300 do s = s + t[i] end p("float", s)
  t[260] = "11" s = 0 for i = 1, 300 do s = s + t[i] end p("string", s)
  t = fill(1, 300) for i = 1, 300 do t[i] = i % 2 == 0 end s = 0 for i = 1, 300 do if t[i] then s = s + i end end p("bools", s)
end
do -- metatables appear in the loop
  local t = fill(1, 100) local s = 0
  for i = 1, 150 do if i == 60 then setmetatable(t, {__index = function(_, k) return -k end}) end s = s + (t[i] or 0) end p("meta", s)
  local w = 0 t = fill(1, 50)
  for i = 1, 120 do if i == 30 then setmetatable(t, {__newindex = function(a, k, v) w = w + v end}) end t[i] = i * 2 end p("newindex", w, #t)
end
do -- small tables: literals, taken apart from the middle
  local s = 0
  for i = 1, 300 do local v = {i, i + 1, i + 2} v[2] = nil s = s + (v[3] or 0) + (v[2] or 1) v[2] = 4 s = s + v[2] + v[1] end p("small", s)
  for i = 1, 300 do local v = {i, i, i, i} v[4] = nil v[4] = 9 v.x = 1 s = s + #v + v[4] end p("small2", s)
end
do -- a write that makes the list another kind of table, and another one after it in the same turn
  local b = fill(1, 64, function(i) return i * 3 % 6 end)
  for r = 1, 20 do for i = -3, 64, 2 do b[i + 7] = 1 b[i + 7] = 33 end end p("twice", sum(b))
  local c, a = fill(1, 64), fill(1, 64)
  for r = 1, 20 do for i = 1, 64 do c[i * 2] = i a[i] = r c[i] = a[i] + 1 end end p("twice2", sum(c), sum(a))
  local x = fill(1, 40) local y = x
  for i = 1, 40 do x[i + 41] = i y[i] = -i end p("two names", sum(x), sum(y))
end
print(table.concat(out, "\n"))
do -- several targets: assigned from the last to the first
local a, t, i = 0, {}, 1
a, a = 1, 2 print(a)
t.x, t.x = 3, 4 print(t.x)
i, t[i], t[i + 1] = i + 1, 20, 21 print(i, t[1], t[2])
g, g, g = 1, 2 print(g)
local log = {} local m = setmetatable({}, {__newindex = function(_, k, v) log[#log + 1] = k .. "=" .. tostring(v) end})
m.a, m.b, m.c = 1, 2, 3 print(table.concat(log, " "))
end
