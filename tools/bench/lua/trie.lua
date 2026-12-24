local seed, nxt, ends, nodes, words = 9, {}, {[0] = 0}, 1, {}
for i = 0, 25 do nxt[i] = 0 end
for w = 1, 20000 do
  local word = {}
  seed = (seed * 16807) % 2147483647
  local n = 3 + seed % 6
  for i = 1, n do seed = (seed * 16807) % 2147483647; word[i] = seed % 8 end
  words[w] = word
end
for w = 1, #words do
  local at = 0
  for _, c in ipairs(words[w]) do
    local t = nxt[at * 26 + c]
    if t == 0 then
      t = nodes; nodes = nodes + 1
      for j = 0, 25 do nxt[t * 26 + j] = 0 end
      ends[t] = 0
      nxt[at * 26 + c] = t
    end
    at = t
  end
  ends[at] = ends[at] + 1
end
local found = 0
for rep = 1, 120 do
  for w = 1, #words do
    local at = 0
    for _, c in ipairs(words[w]) do at = nxt[at * 26 + c] end
    found = found + ends[at]
  end
end
print(nodes, found)
