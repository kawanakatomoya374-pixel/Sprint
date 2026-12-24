local function run()
  local total = 0
  for i = 0, 799999 do
    local line = "item " .. i .. ": qty=" .. (i % 9) .. " name=n" .. (i % 13)
    total = total + #line
  end
  print(total)
end
run()
