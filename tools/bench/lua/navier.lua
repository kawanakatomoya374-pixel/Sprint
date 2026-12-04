local N = 96
local SZ = (N + 2) * (N + 2)
local function lin_solve(x, x0, a, c)
  local inv = 1.0 / c
  for k = 1, 20 do
    for j = 1, N do
      local row = j * (N + 2)
      for i = 1, N do
        local p = row + i
        x[p] = (x0[p] + a * (x[p - 1] + x[p + 1] + x[p - N - 2] + x[p + N + 2])) * inv
      end
    end
  end
end
local x, x0 = {}, {}
for i = 0, SZ + N + 4 do x[i] = 0.0; x0[i] = ((i * 7) % 13) * 0.1 end
for step = 1, 12 do lin_solve(x, x0, 0.2, 1.8) end
local t = 0.0
for i = 0, SZ - 1 do t = t + x[i] end
print(math.floor(t * 1000))
