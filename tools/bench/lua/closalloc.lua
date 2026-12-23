local function adder(k) return function(x) return x + k end end
local function run()
  local s = 0
  for i = 0, 599999 do s = s + adder(i)(1) end
  print(s)
end
run()
