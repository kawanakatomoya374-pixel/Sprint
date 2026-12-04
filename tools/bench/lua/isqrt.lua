local floor=math.floor
local function isqrt(n)
  if n<2 then return n end
  local x=n
  local y=floor((x+1)/2)
  while y<x do x=y y=floor((x+floor(n/x))/2) end
  return x
end
local s=0
for i=1,399999 do s=s+isqrt(i*997) end
print(s)
