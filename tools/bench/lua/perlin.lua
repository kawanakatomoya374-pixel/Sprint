local floor, band = math.floor, bit.band
local function fade(t) return t * t * t * (t * (t * 6.0 - 15.0) + 10.0) end
local function lerp(t, a, b) return a + t * (b - a) end
local function grad(h, x, y)
  local u = band(h, 1) == 0 and x or -x
  local v = band(h, 2) == 0 and y or -y
  return u + v
end
local function noise(p, x, y)
  local fx, fy = floor(x), floor(y)
  local xi, yi, xf, yf = band(fx, 255), band(fy, 255), x - fx, y - fy
  local u, v = fade(xf), fade(yf)
  local a, b = p[xi] + yi, p[xi + 1] + yi
  return lerp(v, lerp(u, grad(p[a], xf, yf), grad(p[b], xf - 1.0, yf)), lerp(u, grad(p[a + 1], xf, yf - 1.0), grad(p[b + 1], xf - 1.0, yf - 1.0)))
end
local p, s = {}, 0
for i = 0, 511 do p[i] = (i * 167 + 13) % 256 end
for r = 0, 49 do for y = 0, 199 do for x = 0, 199 do s = s + noise(p, x * 0.07 + r, y * 0.07) end end end
print(string.format("%.17g", s))
