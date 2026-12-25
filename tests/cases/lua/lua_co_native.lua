-- coroutines that stop and go on inside compiled code
local yield, wrap, create, resume, status = coroutine.yield, coroutine.wrap, coroutine.create, coroutine.resume, coroutine.status
local function drain(f, n) local s = 0 for i = 1, n do local v = f(i) if v == nil then break end s = s + v end return s end
-- a loop, values both ways
print(drain(wrap(function(a) local t = 0 while true do t = t + a a = yield(t) end end), 3000))
-- floats, strings, tables kept over the stop
print(drain(wrap(function() local x, s, t = 0.5, "", {} for i = 1, 5000 do x = x * 1.0001 + i % 3 s = s .. "a" if #s > 20 then s = "" end t[(i - 1) % 50 + 1] = x yield(x + #s + #t) end end), 6000))
-- several values, none, nil
local g = wrap(function() local a, b, c = 1, 2, 3 for i = 1, 2000 do a, b, c = yield(a, b, c) a = (a or 0) + 1 end return "end", 7 end)
local a, b, c = g() for i = 1, 1999 do a, b, c = g(c, a, b) end print(a, b, c, g())
local h = wrap(function() for i = 1, 500 do local n = select('#', yield()) assert(n == i % 4, n) end end) h()
for i = 1, 499 do if i % 4 == 0 then h() elseif i % 4 == 1 then h(nil) elseif i % 4 == 2 then h(nil, nil) else h(1, nil, 3) end end
-- recursion: the call that stops lies deep in compiled functions
local function walk(t) if t then walk(t[1]) yield(t[2]) walk(t[3]) end end
local function build(lo, hi) if lo > hi then return nil end local m = math.floor((lo + hi) / 2) return {build(lo, m - 1), m, build(m + 1, hi)} end
local tree = build(1, 2000) for r = 1, 5 do local s, k = 0, 0 for v in wrap(function() walk(tree) end) do k = k + 1 s = s + v * k end print(s, k) end
local function perm(a, n) if n == 0 then yield(a) else for i = 1, n do a[i], a[n] = a[n], a[i] perm(a, n - 1) a[i], a[n] = a[n], a[i] end end end
local cnt, sum = 0, 0 for p in wrap(function() perm({1, 2, 3, 4, 5, 6, 7}, 7) end) do cnt = cnt + 1 sum = sum + p[1] * p[7] end print(cnt, sum)
-- deeper than what is kept of the native stack
local function deep(n) if n == 0 then yield(1) return 0 end return 1 + deep(n - 1) end
local dd = 0 for r = 1, 200 do local w = wrap(function() local s = 0 for i = 1, 60 do s = s + deep(i) end return s end) while true do local v = w() dd = dd + v if v ~= 1 then break end end end print(dd)
-- errors after a stop, caught inside and outside
local e = create(function() for i = 1, 1000 do local v = yield(i) if v == 777 then error("seven") end if v == 5 then local x = nil; x = x.y end end end)
resume(e) for i = 10, 700 do assert(resume(e, i)) end print(resume(e, 777)) print(status(e), resume(e))
local e2 = wrap(function() for i = 1, 400 do local ok, m = pcall(function() local v = i * 2 if i % 7 == 0 then error({i}) end return v end) yield(ok and m or m[1]) end end)
print(drain(e2, 400))
-- many at once, in turn, some dropped half way
local all = {} for i = 1, 300 do all[i] = create(function(x) local n = i while true do n = n + x x = yield(n) end end) end
local tot = 0 for r = 1, 60 do for i = 1, #all do local ok, v = resume(all[i], r) tot = tot + v end if r % 10 == 0 then for i = 1, 50 do table.remove(all, 1) end collectgarbage() end if #all == 0 then break end end print(tot, #all)
-- one inside another
local outer = wrap(function() local inner = wrap(function() for i = 1, 3000 do yield(i) end end) for i = 1, 3000 do yield(inner() * 2) end end) print(drain(outer, 3000))
-- producer, filter, consumer
local function gen(n) return wrap(function() for i = 1, n do yield(i) end end) end
local function filter(p, g) return wrap(function() while true do local n = g() if n == nil then return end if n % p ~= 0 then yield(n) end end end) end
local x, primes = gen(600), {} x() while true do local n = x() if n == nil then break end primes[#primes + 1] = n x = filter(n, x) end print(#primes, primes[#primes])
-- upvalues and closures changed while it waits
local shared = 0 local u = wrap(function() local own = 0 local function inc() own = own + shared end for i = 1, 2000 do inc() yield(own) end end)
local us = 0 for i = 1, 2000 do shared = i % 5 us = us + u() end print(us)
-- the type of what comes in changes
local ty = wrap(function(v) local n = 0 while true do if type(v) == "number" then n = n + v else n = n + #v end v = yield(n) end end)
local last for i = 1, 3000 do last = ty(i < 1000 and 1 or i < 2000 and 0.5 or "abc") end print(last)
print(coroutine.running() == nil or type(coroutine.running()), status(create(print)))
