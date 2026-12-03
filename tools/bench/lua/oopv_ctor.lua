local A = {}; A.__index = A
local B = setmetatable({}, {__index = A}); B.__index = B
local C = setmetatable({}, {__index = B}); C.__index = C
local function newA(o, a) o.a = a; return o end
local function newB(o, a, b) newA(o, a); o.b = b; return o end
local function newC(a, b, c) local o = setmetatable({}, C); newB(o, a, b); o.c = c; return o end
local keep = {}
for i = 0, 999 do keep[#keep+1] = newC(i, i + 1, i + 2) end
local s = 0
for r = 0, 1499 do
  for i = 0, 999 do
    local o = newC(i, r, i + r)
    s = (s + o.a + o.b + o.c) % 1000003
  end
end
print(s)
