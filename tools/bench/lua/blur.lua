local W, H = 640, 480
local function blur(src, dst, k)
  for y = 2, H - 3 do
    for x = 2, W - 3 do
      local s = 0.0
      for dy = 0, 4 do
        for dx = 0, 4 do
          s = s + k[dy * 5 + dx] * src[(y + dy - 2) * W + x + dx - 2]
        end
      end
      dst[y * W + x] = s
    end
  end
end
local src, dst = {}, {}
for i = 0, W * H - 1 do src[i] = (i * 31 % 255) * 1.0; dst[i] = 0.0 end
local k, tot = {}, 0.0
for dy = 0, 4 do for dx = 0, 4 do
  local v = 1.0 / (1 + (dy - 2) * (dy - 2) + (dx - 2) * (dx - 2))
  k[dy * 5 + dx] = v; tot = tot + v
end end
for i = 0, 24 do k[i] = k[i] / tot end
for r = 1, 2 do blur(src, dst, k) end
local t = 0.0
for i = 0, W * H - 1 do t = t + dst[i] end
print(math.floor(t))
