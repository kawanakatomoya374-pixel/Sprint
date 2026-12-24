local byte, sub = string.byte, string.sub
local function esc(s)
  local out, from = {}, 1
  for i = 1, #s do
    local c, r = byte(s, i), nil
    if c == 60 then r = "&lt;" elseif c == 62 then r = "&gt;" elseif c == 38 then r = "&amp;" end
    if r then
      out[#out + 1] = sub(s, from, i - 1)
      out[#out + 1] = r
      from = i + 1
    end
  end
  if from == 1 then return s end
  out[#out + 1] = sub(s, from)
  return table.concat(out)
end
local src, s = {"a < b && c > d", "plain text without any", "<tag attr=1>value</tag>"}, 0
for i = 0, 299999 do s = s + #esc(src[i % 3 + 1]) end
print(s)
