local Machine = {}
Machine.__index = Machine
function Machine:feed(c)
  if c < 10 then
    if self.state ~= 1 then self.numbers = self.numbers + 1; self.state = 1 end
  elseif c < 36 then
    if self.state ~= 2 then self.words = self.words + 1; self.state = 2 end
  else self.state = 0 end
end
local m = setmetatable({state = 0, words = 0, numbers = 0}, Machine)
local seed = 31
for i = 1, 15000000 do seed = (seed * 16807) % 2147483647; m:feed(seed % 40) end
print(m.words, m.numbers)
