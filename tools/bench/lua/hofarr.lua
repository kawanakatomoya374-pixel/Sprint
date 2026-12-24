local function map(a, f) local r = {}; for i = 1, #a do r[i] = f(a[i]) end return r end
local function filter(a, f) local r, n = {}, 0; for i = 1, #a do if f(a[i]) then n = n + 1; r[n] = a[i] end end return r end
local function reduce(a, f, x) for i = 1, #a do x = f(x, a[i]) end return x end
local function any(a, f) for i = 1, #a do if f(a[i]) then return true end end return false end
local function find(a, f) for i = 1, #a do if f(a[i]) then return a[i] end end end
local a, s = {}, 0
for i = 0, 199 do a[i + 1] = (i * 37) % 101 end
for r = 0, 7999 do
  s = s + reduce(filter(map(a, function(x) return x * 2 + r end), function(x) return x % 3 == 0 end), function(p, x) return p + x end, 0)
  if any(a, function(x) return x == 100 end) then s = s + find(a, function(x) return x > 90 end) end
end
print(s)
