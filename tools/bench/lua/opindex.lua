local Vec = {}
Vec.__index = function(self, i) return rawget(self, "d")[i] end
Vec.__newindex = function(self, i, v) rawget(self, "d")[i] = v end
local function new(n) local d = {}; for i = 0, n - 1 do d[i] = 0 end; return setmetatable({d = d, n = n}, Vec) end
local v = new(100)
for r = 1, 16000 do
  for i = 1, v.n - 1 do v[i] = (v[i] + v[i - 1] + i) % 1009 end
end
print(v[99], v[50])
