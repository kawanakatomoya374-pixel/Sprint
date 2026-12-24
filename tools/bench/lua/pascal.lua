local function run()
  local s = 0
  for r = 1, 200 do
    local row = {1}
    for n = 1, 200 do
      local nx = {1}
      for i = 1, #row - 1 do nx[i + 1] = (row[i] + row[i + 1]) % 1000007 end
      nx[#nx + 1] = 1
      row = nx
    end
    for i = 1, #row do s = (s + row[i]) % 1000007 end
  end
  print(s)
end
run()
