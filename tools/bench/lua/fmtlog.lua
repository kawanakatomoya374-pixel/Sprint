local levels = {"info", "warn", "error"}
local total = 0
for rep = 1, 60 do
  local lines = {}
  for i = 0, 19999 do
    lines[#lines + 1] = "[" .. levels[i % 3 + 1] .. "] request " .. i .. " took " .. (i % 250) .. " ms"
  end
  local text = table.concat(lines, "\n")
  total = total + #text
end
print(total)
