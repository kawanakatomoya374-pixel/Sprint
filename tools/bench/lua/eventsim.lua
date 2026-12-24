local Sim = {}
Sim.__index = Sim
function Sim:at(t, kind, id)
  local e, q = {t = t, kind = kind, id = id}, self.q
  local i = self.n + 1
  self.n = i
  q[i] = e
  while i > 1 and q[i - 1].t < t do q[i] = q[i - 1]; i = i - 1 end
  q[i] = e
end
function Sim:step()
  local e = self.q[self.n]
  self.q[self.n] = nil
  self.n = self.n - 1
  self.now = e.t
  if e.kind == "arrive" then
    self.waiting = self.waiting + 1
    self:at(e.t + 3 + e.id % 4, "leave", e.id)
    self:at(e.t + 5, "arrive", e.id + 1)
  else
    self.waiting = self.waiting - 1
    self.served = self.served + 1
  end
end
local s = setmetatable({now = 0, q = {}, n = 0, served = 0, waiting = 0}, Sim)
for i = 0, 7 do s:at(i, "arrive", i * 1000) end
for i = 1, 600000 do s:step() end
print(s.now, s.served, s.waiting)
