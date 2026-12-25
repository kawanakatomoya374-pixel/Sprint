-- __index functions called from compiled loops: side effects once, errors, recursion, variables that change under the loop
local calls = 0
local c = setmetatable({}, {__index = function(t, k) calls = calls + 1 return k * 2 end})
local s = 0
for i = 1, 3000 do s = s + c[i] end
print(s, calls)
-- memoised, recursive
local fib fib = setmetatable({1, 1}, {__index = function(t, n) local v = (t[n - 1] + t[n - 2]) % 1000007 t[n] = v return v end})
local x = 0 for i = 1, 2000 do x = (x + fib[i]) % 1000003 end print(x, fib[2000])
-- an error now and then: the function runs once for each
local n, bad = 0, 0
local e = setmetatable({}, {__index = function(t, k) n = n + 1 if k % 7 == 0 then error("no " .. k) end return k end})
local last
for i = 1, 3000 do local ok, v = pcall(function() local q = 0 for j = i, i + 2 do q = q + e[j] end return q end) if ok then s = s + v else bad = bad + 1 last = v end end
print(s, n, bad, (last:gsub("^.-:(%d+):", "%1")))
local got = 0
local function run() for i = 1, 5000 do got = got + e[i * 7 + 1] if i == 4000 then got = got + e[7] end end end
print(pcall(run)) print(got, n)
-- levels: the line of the caller
local lv = setmetatable({}, {__index = function(t, k) if k == 900 then error("level", 2) end return 1 end})
local function lines() local q = 0
  for i = 1, 1000 do
    q = q + lv[i]
  end return q end
print(pcall(lines))
-- the function changes what the loop uses
total = 0
local step = 1
local w = setmetatable({}, {__index = function(t, k) if k == 1500 then total = total + 0.5 step = 2.5 end if k == 1700 then total = tostring(total) end return step end})
for i = 1, 2000 do total = total + w[i] end print(total)
local arr = {} for i = 1, 100 do arr[i] = i end
local sh = setmetatable({}, {__index = function(t, k) arr[k] = nil arr["x" .. k] = k return k end})
local z = 0 for r = 1, 40 do for i = 1, 100 do z = z + (arr[i] or 0) + sh[i] end end print(z, #arr)
-- several values, none, nil, false
local mv = setmetatable({}, {__index = function(t, k) if k % 4 == 0 then return end if k % 4 == 1 then return k, 2, 3 end if k % 4 == 2 then return false end return nil end})
local cn, cf, cv = 0, 0, 0
for i = 1, 4000 do local v = mv[i] if v == nil then cn = cn + 1 elseif v == false then cf = cf + 1 else cv = cv + v end end print(cn, cf, cv)
-- the handler goes away, or becomes a table
local mt = {__index = function(t, k) return 1 end} local g = setmetatable({}, mt) local h = 0
for i = 1, 3000 do if i == 2000 then mt.__index = {[2500] = 100} end h = h + (g[i] or 0) end print(h)
-- strings as keys, a chain of functions
local base = setmetatable({}, {__index = function(t, k) return #k end})
local der = setmetatable({}, {__index = function(t, k) return base[k .. "!"] end}) local names = {"a", "bb", "ccc"} local l = 0
for i = 1, 3000 do l = l + der[names[i % 3 + 1]] end print(l)
-- inside a coroutine; garbage
local co = coroutine.wrap(function() local q = 0 for i = 1, 3000 do q = q + c[i] if i % 1000 == 0 then coroutine.yield(q) end end return -q end) print(co(), co(), co(), co())
local gar = setmetatable({}, {__index = function(t, k) return {k, {k}, "s" .. k} end}) local gs = 0
for i = 1, 20000 do local v = gar[i] gs = gs + v[2][1] + #v[3] end print(gs)
-- deep: every level is a call in compiled code
local deep deep = setmetatable({}, {__index = function(t, k) if k == 0 then return 0 end local q = 0 for i = 1, 2 do q = q + 1 end return deep[k - 1] + q end})
for i = 1, 300 do x = deep[30] end print(x)
