local function split(line)
  local o = {}
  for p in line:gmatch("[^,]+") do o[#o + 1] = p end
  return o
end
local function run()
  local line = "a1,b22,c333,d4444,e55555,f666666"
  local s = 0
  for i = 0, 149999 do
    local parts = split(line)
    local j = table.concat(parts, ";")
    s = s + #parts + #j + #parts[i % 6 + 1]
  end
  print(s)
end
run()
