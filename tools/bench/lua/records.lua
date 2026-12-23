local function run()
  local items = {}
  for i = 0, 1999 do items[i + 1] = {id = i, price = i % 97 + 1, qty = i % 5, total = 0} end
  local s = 0
  for r = 0, 1499 do
    for i = 1, #items do
      local it = items[i]
      it.total = it.price * it.qty + r
      if it.total > 100 then s = s + it.total else s = s + it.id % 3 end
    end
  end
  print(s)
end
run()
