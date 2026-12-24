local Scc = {}
Scc.__index = Scc
function Scc.new(g, n)
  local idx, low, onst = {}, {}, {}
  for i = 0, n - 1 do idx[i] = -1; low[i] = 0; onst[i] = false end
  return setmetatable({g = g, index = 0, idx = idx, low = low, onst = onst, st = {}, top = 0, count = 0}, Scc)
end
function Scc:visit(v)
  self.idx[v] = self.index
  self.low[v] = self.index
  self.index = self.index + 1
  self.top = self.top + 1
  self.st[self.top] = v
  self.onst[v] = true
  local gv = self.g[v]
  for i = 1, #gv do
    local w = gv[i]
    if self.idx[w] < 0 then
      self:visit(w)
      if self.low[w] < self.low[v] then self.low[v] = self.low[w] end
    elseif self.onst[w] then
      if self.idx[w] < self.low[v] then self.low[v] = self.idx[w] end
    end
  end
  if self.low[v] == self.idx[v] then
    self.count = self.count + 1
    while true do
      local w = self.st[self.top]
      self.top = self.top - 1
      self.onst[w] = false
      if w == v then break end
    end
  end
end
local n, g = 100, {}
for i = 0, n - 1 do g[i] = {} end
for i = 0, n - 1 do
  local e = g[i]
  e[#e + 1] = (i * 7 + 3) % n
  e[#e + 1] = (i * i + 1) % n
  if i % 3 == 0 then e[#e + 1] = (i + 1) % n end
end
local s = 0
for r = 1, 6000 do
  local t = Scc.new(g, n)
  for v = 0, n - 1 do if t.idx[v] < 0 then t:visit(v) end end
  s = s + t.count
end
print(s)
