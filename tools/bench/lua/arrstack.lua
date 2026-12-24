local function run()
  local st, s = {}, 0
  for i = 0, 2999999 do
    st[#st + 1] = i % 100
    if #st > 20 then
      s = s + st[#st] + st[#st - 9]
      while #st > 5 do s = s + table.remove(st) end
    end
  end
  print(s)
end
run()
