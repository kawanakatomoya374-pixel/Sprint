local byte = string.byte
local P = {}
P.__index = P
function P:expr()
  local v = self:term()
  while self.p <= #self.s do
    local c = byte(self.s, self.p)
    if c == 43 then self.p = self.p + 1; v = v + self:term()
    elseif c == 45 then self.p = self.p + 1; v = v - self:term()
    else break end
  end
  return v
end
function P:term()
  local v = self:factor()
  while self.p <= #self.s and byte(self.s, self.p) == 42 do
    self.p = self.p + 1
    v = v * self:factor() % 1000003
  end
  return v
end
function P:factor()
  if byte(self.s, self.p) == 40 then
    self.p = self.p + 1
    local v = self:expr()
    self.p = self.p + 1
    return v
  end
  local v = 0
  while self.p <= #self.s and byte(self.s, self.p) >= 48 and byte(self.s, self.p) <= 57 do
    v = v * 10 + byte(self.s, self.p) - 48
    self.p = self.p + 1
  end
  return v
end
local src, s = "(12+34)*5-(6*(7+8)-9)*3+128*(4-2)*(3+(1+2)*3)", 0
for i = 1, 100000 do s = s + setmetatable({s = src, p = 1}, P):expr() end
print(s)
