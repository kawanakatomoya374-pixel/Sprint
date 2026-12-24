local function run()
  local names, a = {"ann", "bob", "cat", "dan", "eve", "fay", "gus"}, {}
  for i = 0, 1999 do a[i + 1] = names[(i * 5 + math.floor(i / 7)) % 7 + 1] end
  local s = 0
  for r = 0, 1799 do
    for i = 1, #a - 1 do
      if a[i] == "cat" then s = s + 1 end
      if a[i] == a[i + 1] then s = s + 2 end
    end
    a[1], a[r + 2] = a[r + 2], a[1]
  end
  print(s)
end
run()
