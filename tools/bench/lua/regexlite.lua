local byte = string.byte
local matchhere, matchstar
function matchhere(re, i, s, j)
  if i > #re then return true end
  if i < #re and byte(re, i + 1) == 42 then return matchstar(byte(re, i), re, i + 2, s, j) end
  if j <= #s and (byte(re, i) == 46 or byte(re, i) == byte(s, j)) then return matchhere(re, i + 1, s, j + 1) end
  return false
end
function matchstar(c, re, i, s, j)
  while true do
    if matchhere(re, i, s, j) then return true end
    if j <= #s and (byte(s, j) == c or c == 46) then j = j + 1 else return false end
  end
end
local function search(re, s)
  for j = 1, #s + 1 do if matchhere(re, 1, s, j) then return j - 1 end end
  return -1
end
local words = {"the quick brown fox", "jumps over the lazy dog", "aaaaaaaaab", "hello world"}
local res, s = {"o.*o", "a*b", "z.*g", "wor", "qu.ck", "x$"}, 0
for r = 1, 15000 do
  for _, re in ipairs(res) do for _, w in ipairs(words) do s = s + search(re, w) end end
end
print(s)
