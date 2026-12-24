local function run()
  local text = string.rep("the quick brown fox jumps over the lazy dog ", 200)
  local s = 0
  for r = 1, 30 do
    for i = 1, #text do
      local c = text:sub(i, i)
      if c == " " then s = s + 1 elseif ("aeiou"):find(c, 1, true) then s = s + 100 end
    end
  end
  print(s)
end
run()
