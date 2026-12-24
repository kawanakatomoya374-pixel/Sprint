local function permute(n, used, cur)
  if #cur == n then return cur[1] * 10 + cur[n] end
  local s = 0
  for i = 0, n - 1 do
    if not used[i] then
      used[i] = true
      cur[#cur + 1] = i
      s = s + permute(n, used, cur)
      cur[#cur] = nil
      used[i] = false
    end
  end
  return s
end
local function run()
  local t = 0
  for r = 1, 5 do
    local used = {}
    for i = 0, 7 do used[i] = false end
    t = t + permute(8, used, {})
  end
  print(t)
end
run()
