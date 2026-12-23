local function run()
  local s = 0
  for i = 0, 9999999 do
    local n, v = i % 7
    if n == 0 then v = 1 elseif n == 1 then v = 3 elseif n == 2 then v = i % 11 elseif n == 3 then v = 5 elseif n == 4 then v = -2 elseif n > 5 then v = 7 else v = 0 end
    s = s + v
  end
  print(s)
end
run()
