-- tables used as queues: entries leave at the front while new ones come at the end
local function sum(t) local s, n = 0, 0 for k, v in pairs(t) do s = s + k * v n = n + 1 end return s, n end
-- one queue that goes round for a long time, short and long
for _, lag in ipairs({1, 2, 7, 8, 9, 10, 63, 64, 65, 1000}) do
  local q, head, tail, got = {}, 1, 0, 0
  for i = 1, 5000 do
    tail = tail + 1 q[tail] = i
    if tail - head >= lag then got = got + q[head] * 3 q[head] = nil head = head + 1 end
  end
  print(lag, got, tail - head, #q == tail or #q == 0, sum(q))
  while head <= tail do got = got + q[head] q[head] = nil head = head + 1 end
  print(got, next(q))
  q[3] = 1 q[1] = 5 q.x = 2
  print(q[1], q[2], q[3], q.x)
end
-- removed at the front while it is walked over
local t = {} for i = 1, 40 do t[i] = i end
local seen = 0
for k, v in pairs(t) do seen = seen + v t[k] = nil end
print(seen, next(t))
for i = 1, 40 do t[i] = i end
for i = 1, 5 do t[i] = nil end
seen = 0
for k, v in pairs(t) do seen = seen + v if k % 2 == 0 then t[k] = nil end end
print(seen, sum(t))
-- next with a key that has just been removed
t = {} for i = 1, 30 do t[i] = i * 2 end
local k, v = next(t) local n = 0
while k do t[k] = nil n = n + v k, v = next(t, k) end
print(n, next(t))
-- a double-ended queue
local d, l, r = {}, 1, 0
for i = 1, 3000 do
  if i % 3 == 0 then l = l - 1 d[l] = i else r = r + 1 d[r] = i end
  if i % 5 == 0 then d[l] = nil l = l + 1 end
  if i % 7 == 0 then d[r] = nil r = r - 1 end
end
local a, c = 0, 0 for i = l, r do a = a + d[i] * i c = c + 1 end print(a, c, r - l)
-- holes in the middle, then other keys
t = {} for i = 1, 100 do t[i] = i end
t[1] = nil t[2] = nil t[50] = nil t[3] = nil t.name = "q" t[2] = 7 t[0.5] = 1
local x = 0 for i = 1, 100 do x = x + (t[i] or 0) end print(x, t.name, t[0.5], t[1], t[2], t[50])
t = {} for i = 1, 100 do t[i] = {i} end
for i = 1, 90 do t[i] = nil end for i = 101, 130 do t[i] = {i} end
collectgarbage() x = 0 for i = 91, 130 do x = x + t[i][1] end print(x, t[90], t[131])
table.insert(t, 131, {131}) print(t[131][1])
-- queues that are thrown away half empty
for j = 1, 300 do local q = {} for i = 1, 60 do q[i] = {i} end for i = 1, 30 + j % 20 do q[i] = nil end end
print("ok")
-- a cache that is filled in the first round and read in the others
local sq = setmetatable({}, {__index = function(c, i) local w = i * i rawset(c, i, w) return w end})
local s = 0 for round = 1, 6 do for i = 1, 3000 do s = s + sq[i] end end print(s)
-- an integer beside a float in a comparison that decides the way
local m, y = 0, 0.25 for i = 1, 5000 do if y < i then m = m + 1 end y = y + 0.75 if y > i then y = 0.5 end end print(m, y)
