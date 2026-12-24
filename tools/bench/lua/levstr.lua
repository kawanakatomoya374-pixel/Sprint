local byte, min = string.byte, math.min
local function dist(a, b)
  local m = #b
  local prev = {}
  for j = 0, m do prev[j] = j end
  for i = 1, #a do
    local cur = {[0] = i}
    for j = 1, m do
      if byte(a, i) == byte(b, j) then cur[j] = prev[j - 1]
      else cur[j] = min(prev[j - 1], prev[j], cur[j - 1]) + 1 end
    end
    prev = cur
  end
  return prev[m]
end
local words = {"kitten", "sitting", "saturday", "sunday", "rosettacode", "raisethysword", "algorithm", "altruistic"}
local s = 0
for r = 1, 500 do
  for _, a in ipairs(words) do for _, b in ipairs(words) do s = s + dist(a, b) end end
end
print(s)
