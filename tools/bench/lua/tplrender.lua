local function render(t, vars)
  local out, i = {}, 1
  while true do
    local a = t:find("{{", i, true)
    if not a then out[#out + 1] = t:sub(i); break end
    local b = t:find("}}", a, true)
    out[#out + 1] = t:sub(i, a - 1)
    out[#out + 1] = vars[t:sub(a + 2, b - 1)]
    i = b + 2
  end
  return table.concat(out)
end
local t, s = "<li id='{{id}}'><b>{{name}}</b> costs {{price}} ({{note}})</li>", 0
for i = 0, 99999 do s = s + #render(t, {id = tostring(i), name = "widget", price = "12.50", note = "ok"}) end
print(s)
