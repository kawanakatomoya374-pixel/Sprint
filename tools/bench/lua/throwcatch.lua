local function check(i)
  if i % 10 == 0 then error({kind = "ValueError", message = "bad"}) end
  return i % 7
end
local s, bad = 0, 0
for i = 0, 499999 do
  local ok, e = pcall(check, i)
  if ok then s = s + e elseif e.kind == "ValueError" then bad = bad + 1 end
end
print(s, bad)
