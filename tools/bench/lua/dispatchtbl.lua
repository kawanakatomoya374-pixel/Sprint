local function op_add(a, b) return a + b end
local function op_sub(a, b) return a - b end
local function op_mix(a, b) return (a * 31 + b) % 65521 end
local function run()
  local ops = {add = op_add, sub = op_sub, mix = op_mix}
  local names = {"add", "mix", "sub", "mix"}
  local acc = 1
  for i = 0, 9999999 do acc = ops[names[i % 4 + 1]](acc, i % 1000) end
  print(acc)
end
run()
