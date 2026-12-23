local function run()
  local words = {"alpha", "beta", "gamma", "delta", "epsilon"}
  local s = 0
  for i = 0, 499999 do
    local w = words[i % 5 + 1]
    local u = w:upper()
    local r = w:gsub("a", "o")
    local p = r:find("o", 1, true)
    s = s + #u + (p and p - 1 or -1) + (w:find("lt", 1, true) and 1 or 0)
  end
  print(s)
end
run()
