count = 0
total = 0
table1 = {[0] = 0, 0, 0, 0}
function tick(i)
  count = count + 1
  if i % 3 == 0 then total = total + i end
  local k = i % 4
  table1[k] = table1[k] + 1
end
for i = 0, 7999999 do tick(i) end
print(count, string.format("%.0f", total), table1[2])
