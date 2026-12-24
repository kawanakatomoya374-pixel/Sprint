local box = {0}
local function work(i)
  local r = table.remove(box) + i
  box[#box + 1] = i
  return r
end
local function run()
  local s = 0
  for i = 0, 1999999 do s = s + work(i) end
  print(s, #box)
end
run()
