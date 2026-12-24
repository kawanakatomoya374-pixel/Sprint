local A = {}
A.__index = A
function A:balance() return self.bal end
function A:deposit(n)
  if n <= 0 then return false end
  self.bal = self.bal + n
  self.log = self.log + 1
  return true
end
function A:withdraw(n)
  if n > self:balance() then return false end
  self.bal = self.bal - n
  self.log = self.log + 1
  return true
end
local function transfer(a, b, n) if a:withdraw(n) then b:deposit(n); return true end return false end
local as, ok = {}, 0
for i = 0, 9 do as[i + 1] = setmetatable({bal = 1000 * (i + 1), log = 0}, A) end
for i = 0, 1999999 do if transfer(as[i % 10 + 1], as[(i * 7 + 3) % 10 + 1], (i * 31) % 500) then ok = ok + 1 end end
local s = 0
for i = 1, 10 do s = s + as[i]:balance() * 3 + as[i].log end
print(ok, s)
