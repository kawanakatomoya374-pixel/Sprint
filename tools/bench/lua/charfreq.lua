local byte, sub = string.byte, string.sub
local function run()
  local text, counts, total = "it was the best of times it was the worst of times", {}, 0
  for i = 0, 255 do counts[i] = 0 end
  for r = 1, 300000 do
    for i = 1, #text do local c = byte(text, i); counts[c] = counts[c] + 1 end
  end
  local t = {}
  for r = 1, 20000 do
    for i = 1, #text do local ch = sub(text, i, i); t[ch] = (t[ch] or 0) + 1 end
  end
  for i = 0, 255 do total = (total * 7 + counts[i]) % 1000003 end
  print(total, t["t"], t[" "])
end
run()
