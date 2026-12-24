local function check(i) if i % 7 == 0 then error("seven") end return i end
local function middle(i) return check(i) * 2 end
local sum, caught = 0, 0
for i = 0, 1499999 do
  local ok, v = pcall(middle, i)
  if ok then sum = sum + v else caught = caught + 1 end
end
print(sum, caught)
