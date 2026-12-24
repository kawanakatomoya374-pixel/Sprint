local function run()
  local s = 0
  for r = 0, 1499 do
    local a, b, nb = {}, {}, 0
    for i = 0, 399 do
      a[(i * 3 + r) % 1000] = true
      local k = (i * 5 + r) % 1000
      if not b[k] then nb = nb + 1 b[k] = true end
    end
    local inter, uni = 0, nb
    for k in pairs(a) do
      if b[k] then inter = inter + 1 else uni = uni + 1 end
    end
    s = s + inter * 1000 + uni
  end
  print(s)
end
run()
