local function area(s)
  if type(s) == "table" then
    if s.kind == "circle" and s.r ~= nil then return 3 * s.r * s.r end
    if s.kind == "rect" and s.w ~= nil and s.h ~= nil then return s.w * s.h end
    if #s == 2 then return s[1] * s[2] end
    if #s == 3 then return s[1] + s[2] + s[3] end
  end
  return 0
end
local shapes = {{kind = "circle", r = 3}, {kind = "rect", w = 4, h = 5}, {2, 3}, {1, 2, 3}, 7}
local s = 0
for i = 0, 1499999 do s = s + area(shapes[i % 5 + 1]) end
print(s)
