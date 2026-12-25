-- table.insert / table.remove in the middle of tables of every shape, and a loop that removes now and then
local function dump(t) local r = {} for i = 1, #t do r[i] = tostring(t[i]) end return table.concat(r, " ") end
local function shapes()
  local a = {} for i = 1, 20 do a[i] = i end                       -- written in order
  local b = {} for i = 20, 1, -1 do b[i] = i end                   -- written backwards
  local c = {x = 1} for i = 1, 20 do c[i] = i end c.y = 2          -- with other keys
  local d = {1, 2, 3, 4, 5, 6} d.n = 1                             -- small
  local e = {} for i = 1, 20 do e[i] = i end e[10] = nil e[10] = 10   -- one entry put back in
  return {a, b, c, d, e}
end
for k, t in ipairs(shapes()) do
  print(k, table.remove(t, 3), table.remove(t, 1), table.remove(t), table.remove(t, #t), dump(t))
  table.insert(t, 1, "first") table.insert(t, #t, "last but one") table.insert(t, #t + 1, "last") table.insert(t, 4, "four")
  print(k, dump(t), t.x, t.y, t.n)
  while #t > 0 do table.remove(t, math.floor(#t / 2) + 1) end
  print(k, #t, next(t) ~= nil, (table.remove(t)), (table.remove(t, 0)))
end
local t = {} for i = 1, 100 do t[i] = i end
for k = 1, 5000 do local v = table.remove(t, k % 100 + 1) table.insert(t, (k * 7) % 99 + 1, v) end
print(dump(t))
-- the objects moved are fresh (the collector sees them where they went)
local q = {} for i = 1, 60 do q[i] = {i} end
for k = 1, 20000 do table.remove(q, k % 50 + 1) table.insert(q, k % 37 + 1, {k}) end
local s = 0 for i = 1, #q do s = s + q[i][1] * i end print(#q, s)
local bs, sum, gone = {}, 0, 0
for f = 1, 1500 do
  for k = 1, 3 do bs[#bs + 1] = {y = 0, vy = 5 + k} end
  for i = #bs, 1, -1 do local b = bs[i] b.y = b.y + b.vy if b.y > 600 then table.remove(bs, i) gone = gone + 1 end end
  sum = sum + #bs
end
print(sum, gone, #bs)
