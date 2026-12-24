local function run()
  local lines = {}
  for i = 0, 499 do lines[i + 1] = "  key" .. (i % 50) .. " = " .. (i * 3) .. "  " end
  local s = 0
  for r = 1, 200 do
    for _, l in ipairs(lines) do
      local p = l:find("=", 1, true)
      local k = l:sub(1, p - 1):match("^%s*(.-)%s*$")
      local v = tonumber(l:sub(p + 1):match("^%s*(.-)%s*$"))
      s = s + v + #k
    end
  end
  print(s)
end
run()
