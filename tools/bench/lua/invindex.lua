local function run()
  local words, s = {}, 0
  for i = 0, 299 do words[i + 1] = "w" .. i end
  for r = 0, 159 do
    local index = {}
    for d = 0, 399 do
      for k = 0, 11 do
        local w = words[(d * 17 + k * 31 + r) % 300 + 1]
        if index[w] == nil then index[w] = {} end
        local l = index[w]
        l[#l + 1] = d
      end
    end
    for _, w in ipairs(words) do
      local l = index[w]
      if l then s = s + #l * l[1] end
    end
  end
  print(s)
end
run()
