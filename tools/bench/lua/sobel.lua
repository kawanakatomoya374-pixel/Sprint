local abs = math.abs
local function run()
  local w, h, src, dst, s = 160, 120, {}, {}, 0
  for y = 0, h - 1 do for x = 0, w - 1 do src[y * w + x] = (x * x + y * 3 + x * y) % 256; dst[y * w + x] = 0 end end
  for r = 0, 199 do
    for y = 1, h - 2 do
      for x = 1, w - 2 do
        local i = y * w + x
        local gx = src[i - w + 1] + 2 * src[i + 1] + src[i + w + 1] - src[i - w - 1] - 2 * src[i - 1] - src[i + w - 1]
        local gy = src[i + w - 1] + 2 * src[i + w] + src[i + w + 1] - src[i - w - 1] - 2 * src[i - w] - src[i - w + 1]
        local v = abs(gx) + abs(gy)
        dst[i] = v > 255 and 255 or v
      end
    end
    s = s + dst[(r * 131) % (w * h)]
  end
  print(s)
end
run()
