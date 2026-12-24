local C = {}
C.__index = C
local function new(re, im) return setmetatable({re = re, im = im}, C) end
C.__add = function(a, b) return new(a.re + b.re, a.im + b.im) end
C.__mul = function(a, b) return new(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re) end
function C:norm() return self.re * self.re + self.im * self.im end
local total = 0
for y = 0, 799 do
  for x = 0, 99 do
    local c, z, n = new(x / 40 - 2, y / 400 - 1), new(0, 0), 0
    while n < 50 and z:norm() <= 4 do z = z * z + c; n = n + 1 end
    total = total + n
  end
end
print(total)
