local floor = math.floor
local function copy(b) local a = {}; for i = 1, #b do a[i] = b[i] end return a end
local function run()
  local s = 0
  for r = 0, 99 do
    local base = {}
    for i = 0, 299 do base[i + 1] = (i * 7919 + r * 31) % 1009 end
    local a = copy(base)
    local n = #a
    for i = 1, n do for j = 1, n - i do if a[j] > a[j + 1] then a[j], a[j + 1] = a[j + 1], a[j] end end end
    s = s + a[11]
    a = copy(base)
    for i = 2, n do
      local v, j = a[i], i - 1
      while j >= 1 and a[j] > v do a[j + 1] = a[j]; j = j - 1 end
      a[j + 1] = v
    end
    s = s + a[21]
    a = copy(base)
    for i = 1, n - 1 do
      local m = i
      for j = i + 1, n do if a[j] < a[m] then m = j end end
      a[i], a[m] = a[m], a[i]
    end
    s = s + a[31]
    a = copy(base)
    local gap = floor(n / 2)
    while gap > 0 do
      for i = gap + 1, n do
        local v, j = a[i], i
        while j > gap and a[j - gap] > v do a[j] = a[j - gap]; j = j - gap end
        a[j] = v
      end
      gap = floor(gap / 2)
    end
    s = s + a[41]
  end
  print(s)
end
run()
