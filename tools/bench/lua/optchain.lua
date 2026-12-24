local function run()
  local users = {}
  for i = 0, 999 do
    if i % 3 == 0 then users[#users + 1] = {name = "a", addr = {zip = i}}
    elseif i % 3 == 1 then users[#users + 1] = {name = "b"}
    else users[#users + 1] = {name = "c"} end
  end
  local s = 0
  for r = 1, 6000 do
    for i = 1, #users do
      local u = users[i]
      local a = u.addr
      local z = a and a.zip
      s = s + (z or 1)
    end
  end
  print(s)
end
run()
