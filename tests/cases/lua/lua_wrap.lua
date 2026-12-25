-- coroutine.wrap called from compiled code: arguments, results, errors, the end, nesting
local wrap, yield = coroutine.wrap, coroutine.yield
local function count(...) return select("#", ...), ... end
local echo = wrap(function(...)
  local n, s = select("#", ...), 0
  while true do
    local m, a = count(yield(n, s))
    n = m s = s + (tonumber(a) or 0)
  end
end)
local acc = 0
for i = 1, 400 do
  local a, b
  if i % 4 == 0 then a, b = echo() elseif i % 4 == 1 then a, b = echo(i) elseif i % 4 == 2 then a, b = echo(i, i) else a, b = echo(nil, i) end
  acc = (acc * 7 + (a or 99) * 3 + (b or 0)) % 1000003
end
print(acc)
-- a generator that ends, and the call after the end
local function gen(n) return wrap(function() for i = 1, n do yield(i, i * 2) end return "end" end) end
local s = 0
for r = 1, 50 do local g = gen(20) for i = 1, 20 do local a, b = g() s = s + a + b end assert(g() == "end") if r % 10 == 0 then print(pcall(g)) end end
print(s)
for v in wrap(function() for i = 1, 5 do yield(i) end end) do io.write(v, " ") end print()
-- errors in the coroutine, caught outside, over and over
local bad = 0
for i = 1, 100 do
  local f = wrap(function(x) local y = yield(x + 1) if y > 50 then error({code = y}) elseif y > 40 then error("late " .. y, 0) end return y end)
  f(i)
  local ok, e = pcall(f, i)
  if not ok then bad = bad + (type(e) == "table" and e.code or #e) end
end
print(bad)
print(pcall(function() local f = wrap(function() error('inside') end) for i = 1, 3 do f() end end))
-- wrapped functions that call wrapped functions, and one that calls itself
local function nest(d) if d == 0 then return wrap(function() for i = 1, 30 do yield(i) end end) end
  local inner = nest(d - 1) return wrap(function() while true do local v = inner() if not v then return end yield(v + d) end end) end
local t = 0 for v in nest(4) do t = t + v end print(t)
local me me = wrap(function() local ok, e = pcall(me) yield(ok, e) end) print(me())
-- the same function value is no longer the wrapper
local fs = {function(x) return x end, wrap(function(x) while true do x = yield(x * 2) end end), math.abs}
local q = 0 for i = 1, 300 do q = q + fs[i % 3 + 1](i) end print(q)
print(count(wrap(function() return nil, 2 end)()))
