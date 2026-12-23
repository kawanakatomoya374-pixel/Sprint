local w, h, seed = 2000, 2000, 21
local function if_wall(s) if s % 100 < 40 then return 1 end return 0 end
local g = {}
for i = 0, w * h - 1 do seed = (seed * 16807) % 2147483647; g[i] = if_wall(seed) end
local regions, biggest = 0, 0
for s = 0, w * h - 1 do
  if g[s] == 0 then
    regions = regions + 1
    local size, st = 0, {s}
    g[s] = 2
    while #st > 0 do
      local p = table.remove(st)
      size = size + 1
      local x = p % w
      if x > 0 and g[p - 1] == 0 then g[p - 1] = 2; st[#st + 1] = p - 1 end
      if x < w - 1 and g[p + 1] == 0 then g[p + 1] = 2; st[#st + 1] = p + 1 end
      if p >= w and g[p - w] == 0 then g[p - w] = 2; st[#st + 1] = p - w end
      if p < w * h - w and g[p + w] == 0 then g[p + w] = 2; st[#st + 1] = p + w end
    end
    if size > biggest then biggest = size end
  end
end
print(regions, biggest)
