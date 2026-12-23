local function run()
  local s = 0
  for r = 1, 30 do
    local out = ""
    for i = 0, 2999 do out = out .. (i % 3 == 0 and "x" or "yz") end
    s = s + #out
  end
  print(s)
end
run()
