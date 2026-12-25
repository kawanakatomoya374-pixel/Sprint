-- coroutines: values both ways, errors, wrap, nesting, pcall around yield, natives as bodies, garbage
local co = coroutine
local function show(...) local r = {} for i = 1, select("#", ...) do r[i] = tostring((select(i, ...))) end print(select("#", ...), table.concat(r, " ")) end
local c = co.create(function(a, b, ...)
  show(a, b, ...)
  show(co.yield()) show(co.yield(1)) show(co.yield(nil)) show(co.yield(nil, 2, nil)) show(co.yield(a, b))
  return "end", nil
end)
show(co.resume(c, 1, nil, 3, nil)) show(co.resume(c)) show(co.resume(c, nil)) show(co.resume(c, 1, nil)) show(co.resume(c, "x")) show(co.status(c))
show(co.resume(c, 7, 8, 9)) show(co.status(c)) show(co.resume(c))
local w = co.wrap(function(...) local n = select("#", ...) while true do n = n + select("#", co.yield(n)) end end)
show(w(1, 2), w(), w(nil), w(1, 2, 3))
show(pcall(co.wrap(function() error({}) end)) == false) show(pcall(co.wrap(function() error("boom", 0) end)))
local d = co.wrap(function() return 5 end) show(d()) show(pcall(d))
show(co.resume(co.create(function() error("late", 0) end))) show(co.resume(co.create(function() error() end)))
show(pcall(co.resume, 5)) show(pcall(co.create, 5)) show(pcall(co.yield, 1))
-- a coroutine inside another, status of both, resuming the one that waits
local outer outer = co.create(function(a)
  local inner = co.create(function(b) show(co.status(outer), co.resume(outer)) local x = co.yield(b + 1) return x * 2 end)
  local _, v = co.resume(inner, a) show(co.status(inner), v)
  local y = co.yield(v) show(co.resume(inner, y)) show(co.resume(inner)) return co.running() == outer
end)
show(co.resume(outer, 10)) show(co.resume(outer, 21)) show(co.status(outer))
-- yield through pcall, a metamethod-free loop and a tail call
local p = co.create(function()
  local ok, e = pcall(function() local v = co.yield("in pcall") error("after " .. v, 0) end) show(ok, e)
  for i = 1, 3 do co.yield(i) end return co.yield("tail")
end)
for i = 1, 7 do show(co.resume(p, "r" .. i)) end
show((co.resume(co.create(print), "native", 1))) show(co.wrap(string.rep)("ab", 3)) show(co.resume(co.create(co.yield), 4))
-- generators and a scheduler, hot
local function gen(n) return co.wrap(function() for i = 1, n do co.yield(i, i * i) end end) end
local s = 0 for i, q in gen(5000) do s = s + i + q end print(s)
local function perm(a, n) if n == 0 then co.yield(a) else for i = 1, n do a[n], a[i] = a[i], a[n] perm(a, n - 1) a[n], a[i] = a[i], a[n] end end end
local n, h = 0, 0 for a in co.wrap(function() perm({1, 2, 3, 4, 5, 6}, 6) end) do n = n + 1 h = (h * 7 + a[1] * a[6] + a[3]) % 1000003 end print(n, h)
local tasks, sum = {}, 0
for i = 1, 40 do tasks[i] = co.create(function(a) local t = {} while true do t[#t % 7 + 1] = {a} a = co.yield({#t, a}) if a == "stop" then return i end end end) end
for f = 1, 600 do for i = 1, #tasks do local ok, r = co.resume(tasks[i], i + f) sum = sum + r[1] + r[2] end end
for i = 1, #tasks do local ok, r = co.resume(tasks[i], "stop") sum = sum + r end print(sum, co.status(tasks[1]))
for i = 1, 3000 do local x = co.wrap(function(q) co.yield({q}) end) sum = sum + x(i)[1] end print(sum)
