local V = {} V.__index = V
local function new(x, y) return setmetatable({x = x, y = y}, V) end
local bad = 0
for round = 1, 400 do
  local L, M, N, U = {}, {}, {}, {}
  for i = 1, 40 do L[i] = i * 0.25 M[i] = i * 0.5 + 1 N[i] = i / 7 U[i] = new(i, i * 2.5) end
  for i = 1, 40 do if L[i] ~= i * 0.25 or M[i] ~= i * 0.5 + 1 or N[i] ~= i / 7 or U[i].x ~= i or U[i].y ~= i * 2.5 then bad = bad + 1 end end
end
print(bad)
