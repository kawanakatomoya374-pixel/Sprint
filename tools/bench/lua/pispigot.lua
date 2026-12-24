local floor = math.floor
local function run()
  local out = 0
  for r = 1, 4 do
    local n = 600
    local size, a = floor(n * 10 / 3) + 1, {}
    for i = 0, size - 1 do a[i] = 2 end
    local nines, pre = 0, 0
    for j = 1, n do
      local q = 0
      for i = size - 1, 1, -1 do
        local x = 10 * a[i] + q * (i + 1)
        a[i] = x % (2 * i + 1)
        q = floor(x / (2 * i + 1))
      end
      local x = 10 * a[0] + q
      a[0] = x % 10
      q = floor(x / 10)
      if q == 9 then nines = nines + 1
      elseif q == 10 then out = (out * 10 + pre + 1) % 1000003; nines = 0; pre = 0
      else
        out = (out * 10 + pre) % 1000003
        while nines > 0 do out = (out * 10 + 9) % 1000003; nines = nines - 1 end
        pre = q
      end
    end
  end
  print(out)
end
run()
