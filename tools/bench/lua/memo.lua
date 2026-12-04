local memo = {[1]=0}
local function clen(n)
  local v = memo[n]
  if v then return v end
  local r
  if n % 2 == 0 then r = 1 + clen(n/2) else r = 1 + clen(3*n+1) end
  memo[n] = r
  return r
end
local best, bi = 0, 0
for i=1,199999 do local l = clen(i) if l > best then best = l bi = i end end
print(bi, best)
