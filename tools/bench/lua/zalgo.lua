local byte, min = string.byte, math.min
local function zfunc(s)
  local n, z, l, r = #s, {}, 0, 0
  for i = 0, n - 1 do z[i] = 0 end
  for i = 1, n - 1 do
    local k = 0
    if i < r then k = min(r - i, z[i - l]) end
    while i + k < n and byte(s, k + 1) == byte(s, i + k + 1) do k = k + 1 end
    z[i] = k
    if i + k > r then l = i; r = i + k end
  end
  return z, n
end
local s, total = ("abacabadabacabaeabacabadabacaba#"):rep(40), 0
for r = 0, 2999 do
  local z, n = zfunc(s)
  total = total + z[n - 32] + z[r % 1000]
end
print(total)
