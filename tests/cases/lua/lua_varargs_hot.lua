-- ... in hot loops: passed on, counted, kept, too few and too many of them, handlers of different lengths
local function n(...) return select("#", ...) end
local function second(...) local a, b = ... return b end
local function pack(...) return {...} end
local function fwd(f, ...) return f(...) end
local function sel(i, ...) return (select(i, ...)) end
local function sum(...) local s = 0 for i = 1, select("#", ...) do s = s + (select(i, ...) or 100) end return s end
local function sum2(...) local s, t = 0, {...} for i = 1, #t do s = s + t[i] end return s end
local function opt(a, b, ...) return (a or 1) + (b or 2) * 10 + n(...) end
local s = 0
for i = 1, 20000 do
  s = (s + n() + n(i, nil) + n(nil, nil, nil) + second(i, 2, 3) + (second(i) and 1 or 0) + #pack(i, i) + pack(i, 5)[2]) % 1000003
end
print(s) s = 0
for i = 1, 20000 do s = (s + fwd(n, i, nil, i) + fwd(second, 1, i) + fwd(opt) + fwd(opt, i) + fwd(opt, 1, i, 3, 4) + fwd(fwd, n, 1, 2)) % 1000003 end
print(s) s = 0
for i = 1, 20000 do s = (s + sel(2, 1, i, 3) + sum(i, nil, 3) + sum() + sum2(i, 2, i) + sum2(1)) % 1000003 end
print(s)
local Bus = {} Bus.__index = Bus
function Bus:on(name, f) local q = self[name] or {} self[name] = q q[#q + 1] = f end
function Bus:emit(name, ...) local q = self[name] if q then for i = 1, #q do q[i](...) end end end
local b, x, y = setmetatable({}, Bus), 0, 0
b:on("hit", function(p) x = (x + p) % 1000003 end) b:on("hit", function(p, q, r) y = y + p * q + (r and 1000 or 0) end) b:on("die", function(...) x = x - 1 + n(...) end)
for i = 1, 30000 do
  b:emit("hit", i % 10, 2) b:emit("none", 1)
  if i % 3 == 0 then b:emit("die") end
  if i == 20000 then b:on("hit", function(p, q) y = y - q end) end
  if i > 25000 then b:emit("hit", 0.5, i, true) end
end
print(x, y)
