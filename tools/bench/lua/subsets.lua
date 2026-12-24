local function count(a, i, left)
  if left == 0 then return 1 end
  if i > #a or left < 0 then return 0 end
  return count(a, i + 1, left - a[i]) + count(a, i + 1, left)
end
local a, s = {3, 34, 4, 12, 5, 2, 7, 8, 9, 10, 15, 16, 23, 1, 6, 11, 13, 14}, 0
for r = 0, 59 do s = s + count(a, 1, 40 + r % 30) end
print(s)
