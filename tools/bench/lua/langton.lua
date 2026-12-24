local function run()
  local n, g = 128, {}
  for j = 0, n - 1 do g[j] = {}; for i = 0, n - 1 do g[j][i] = false end end
  local dx, dy = {[0] = 0, 1, 0, -1}, {[0] = -1, 0, 1, 0}
  local x, y, d = 64, 64, 0
  for i = 1, 3000000 do
    local row = g[y]
    if row[x] then d = (d + 3) % 4; row[x] = false else d = (d + 1) % 4; row[x] = true end
    x = (x + dx[d]) % n
    y = (y + dy[d]) % n
  end
  local c = 0
  for j = 0, n - 1 do for i = 0, n - 1 do if g[j][i] then c = c + 1 end end end
  print(c, x, y)
end
run()
