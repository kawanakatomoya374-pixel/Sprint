local function make_counter(step)
  local n = 0
  return function() n = n + step; return n end
end
local cs = {}
for i = 0, 7 do cs[#cs+1] = make_counter(i + 1) end
local s = 0
for r = 0, 399999 do
  for i = 1, #cs do s = (s + cs[i]()) % 1000003 end
end
print(s)
