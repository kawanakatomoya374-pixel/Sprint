-- entries that come and go: the index of a table must not fill up with the places of what was taken out
local t = {n = 0, b = 1, c = 2, d = 3, e = 4, f = 5, g = 6, h = 7, i = 8, j = 9}
local s = 0
for i = 1, 60000 do t[i * 7] = 1 t[i * 7] = nil s = s + #t end
print(s, t.n, t[5], t.j)
for i = 1, 60000 do t["k" .. i % 5000] = i t["k" .. i % 5000] = nil end
print(t.k1, t.j, next({}))
-- a stack with a name in the same table
local st = {n = 0}
for r = 1, 5 do
  for i = 1, 3000 do st.n = st.n + 1 st[st.n] = i end
  for i = 1, 3000 do s = s + st[st.n] st[st.n] = nil st.n = st.n - 1 end
end
print(s, st.n, #st)
-- deletion while going through the table
local u = {}
for i = 1, 40 do u[i * 3] = i u["x" .. i] = i end
local seen = 0
for k, v in pairs(u) do seen = seen + v u[k] = nil end
print(seen, next(u))
for i = 1, 40 do u[i * 5] = i end
local c = 0
for k, v in pairs(u) do if v % 2 == 0 then u[k] = nil end c = c + 1 end
for k, v in pairs(u) do c = c + v end
print(c)
print(pcall(coroutine.status, 3))
print(coroutine.status(coroutine.create(print)), (pcall(coroutine.status)))
