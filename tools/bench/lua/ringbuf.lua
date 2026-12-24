local function run()
  local cap, buf = 64, {}
  for i = 1, cap do buf[i] = 0 end
  local head, sum, best = 1, 0, 0
  for i = 0, 7999999 do
    local v = (i * 7919) % 1009
    sum = sum + v - buf[head]
    buf[head] = v
    head = head + 1
    if head > cap then head = 1 end
    if sum > best then best = sum end
  end
  print(best, sum)
end
run()
