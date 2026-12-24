local function class() local c = {}; c.__index = c; return c end
local Num, Add, Mul, Eval, Depth = class(), class(), class(), class(), class()
function Num:accept(v) return v:num(self) end
function Add:accept(v) return v:add(self) end
function Mul:accept(v) return v:mul(self) end
function Eval:num(n) return n.v end
function Eval:add(n) return (n.a:accept(self) + n.b:accept(self)) % 10007 end
function Eval:mul(n) return n.a:accept(self) * n.b:accept(self) % 10007 end
function Depth:num(n) return 1 end
function Depth:add(n) local a, b = n.a:accept(self), n.b:accept(self); return (a > b and a or b) + 1 end
function Depth:mul(n) return self:add(n) end
local function build(d, k)
  if d == 0 then return setmetatable({v = k}, Num) end
  if (d + k) % 2 == 0 then return setmetatable({a = build(d - 1, k + 1), b = build(d - 1, k + 2)}, Add) end
  return setmetatable({a = build(d - 1, k + 1), b = build(d - 1, k + 3)}, Mul)
end
local t, e, d, s = build(10, 1), setmetatable({}, Eval), setmetatable({}, Depth), 0
for i = 1, 300 do s = s + t:accept(e) + t:accept(d) end
print(s)
