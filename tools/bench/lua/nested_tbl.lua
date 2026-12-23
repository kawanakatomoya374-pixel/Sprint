local function run()
  local stats = {}
  local names, kinds = {"ann", "bob", "cat", "dan"}, {"hit", "miss"}
  for _, n in ipairs(names) do stats[n] = {hit = 0, miss = 0} end
  for i = 0, 999999 do
    local who, k = names[i % 4 + 1], kinds[(i % 7) % 2 + 1]
    local t = stats[who]
    t[k] = t[k] + 1
  end
  local s = 0
  for _, n in ipairs(names) do s = s * 31 + stats[n].hit - stats[n].miss end
  print(s)
end
run()
