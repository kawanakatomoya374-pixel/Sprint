local letters = {"a", "e", "r", "s", "t"}
local seed, groups = 29, {}
for w = 1, 600000 do
  local count = {0, 0, 0, 0, 0}
  for i = 1, 5 do seed = (seed * 16807) % 2147483647; local j = seed % 5 + 1; count[j] = count[j] + 1 end
  local key = ""
  for i = 1, 5 do key = key .. letters[i] .. count[i] end
  groups[key] = (groups[key] or 0) + 1
end
local n, biggest = 0, 0
for k, v in pairs(groups) do n = n + 1; if v > biggest then biggest = v end end
print(n, biggest)
