local function run()
  local s = 0
  for i = 0, 299999 do
    local t = tostring(i * 3)
    s = s + tonumber(t) % 10 + #t
  end
  print(s)
end
run()
