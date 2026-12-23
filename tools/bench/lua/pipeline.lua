local function keep(a, f) local o = {} for i = 1, #a do if f(a[i]) then o[#o + 1] = a[i] end end return o end
local function apply(a, f) local o = {} for i = 1, #a do o[i] = f(a[i]) end return o end
local function run()
  local data = {}
  for i = 0, 999 do data[i + 1] = i % 101 end
  local s = 0
  for r = 0, 1999 do
    local out = apply(keep(apply(data, function(x) return x + r end), function(x) return x % 3 == 0 end), function(x) return x * 2 end)
    for i = 1, #out do s = s + out[i] end
  end
  print(s)
end
run()
