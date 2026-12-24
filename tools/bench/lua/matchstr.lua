local function run()
  local cmds = {"push", "add", "dup", "mul", "drop", "swap", "push", "nop"}
  local a, b, n = 1, 2, 0
  for i = 0, 5999999 do
    local c = cmds[i % 8 + 1]
    if c == "push" then b = a; a = i % 100
    elseif c == "add" then a = (a + b) % 10007
    elseif c == "dup" then b = a
    elseif c == "mul" then a = (a * b + 1) % 10007
    elseif c == "drop" then a = b
    elseif c == "swap" then a, b = b, a
    else n = n + 1 end
  end
  print(a, b, n)
end
run()
