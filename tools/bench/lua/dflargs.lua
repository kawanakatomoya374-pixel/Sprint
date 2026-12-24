local function box(w, h, d) if h == nil then h = 2 end if d == nil then d = 3 end return w * h * d end
local function run()
  local s = 0
  for i = 0, 999999 do s = s + box(i % 10) + box(i % 7, 4) + box(i % 5, nil, 1) end
  print(s)
end
run()
