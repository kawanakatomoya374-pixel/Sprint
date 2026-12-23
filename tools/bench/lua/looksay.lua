local s = {49}
for gen = 1, 46 do
  local t, i, n = {}, 1, #s
  while i <= n do
    local j = i + 1
    while j <= n and s[j] == s[i] do j = j + 1 end
    t[#t + 1] = 48 + j - i
    t[#t + 1] = s[i]
    i = j
  end
  s = t
end
print(#s)
