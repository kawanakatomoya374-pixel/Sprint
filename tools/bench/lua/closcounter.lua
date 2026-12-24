local function make(step)
  local n = 0
  return {inc = function() n = n + step; return n end, get = function() return n end}
end
local cs = {}
for i = 0, 7 do cs[i + 1] = make(i + 1) end
for i = 0, 2999999 do cs[i % 8 + 1].inc() end
local s = 0
for i = 1, 8 do s = s + cs[i].get() end
print(s)
