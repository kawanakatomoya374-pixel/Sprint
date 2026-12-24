local floor = math.floor
local function run()
  local total = 0
  for r = 1, 250 do
    local a = {1}
    for k = 2, 300 do
      local carry = 0
      for i = 1, #a do
        local v = a[i] * k + carry
        a[i] = v % 10000
        carry = floor(v / 10000)
      end
      while carry > 0 do a[#a + 1] = carry % 10000; carry = floor(carry / 10000) end
    end
    for i = 1, #a do total = total + a[i] end
  end
  print(total)
end
run()
