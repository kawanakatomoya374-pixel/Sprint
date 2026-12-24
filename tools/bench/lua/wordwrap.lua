local function run()
  local words = {}
  for i = 0, 399 do words[i + 1] = ("abcdefghij"):sub(1, 1 + (i * 7) % 10) end
  local s = 0
  for r = 1, 4000 do
    local lines, cur = {}, ""
    for _, w in ipairs(words) do
      if #cur + 1 + #w > 60 then lines[#lines + 1] = cur; cur = w
      elseif #cur == 0 then cur = w
      else cur = cur .. " " .. w end
    end
    lines[#lines + 1] = cur
    s = s + #lines + #table.concat(lines, "\n")
  end
  print(s)
end
run()
