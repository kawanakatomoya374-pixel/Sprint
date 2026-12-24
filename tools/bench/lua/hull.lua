local function cross(o, a, b) return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x) end
local function run()
  local s = 0
  for r = 0, 99 do
    local ps = {}
    for i = 0, 999 do ps[i + 1] = {x = (i * 7919 + r) % 1009, y = (i * 104729 + r * 7) % 997} end
    table.sort(ps, function(a, b) if a.x ~= b.x then return a.x < b.x end return a.y < b.y end)
    local h, n = {}, 0
    for i = 1, #ps do
      local p = ps[i]
      while n >= 2 and cross(h[n - 1], h[n], p) <= 0 do h[n] = nil; n = n - 1 end
      n = n + 1
      h[n] = p
    end
    s = s + n
    for i = 1, n do s = s + h[i].x end
  end
  print(s)
end
run()
