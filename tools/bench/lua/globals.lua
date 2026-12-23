local total, count = 0, 0
local function bump(v) total = total + v count = count + 1 end
local function run()
  for i = 0, 4999999 do bump(i % 13) end
  print(total, count)
end
run()
