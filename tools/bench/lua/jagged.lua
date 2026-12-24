local function run()
  local s = 0
  for r = 1, 600 do
    local cube = {}
    for i = 0, 19 do
      local plane = {}
      for j = 0, i do
        local row = {}
        for k = 0, j do row[k + 1] = i * j + k end
        plane[j + 1] = row
      end
      cube[i + 1] = plane
    end
    for _, plane in ipairs(cube) do
      for _, row in ipairs(plane) do
        for _, v in ipairs(row) do s = s + v end
      end
    end
  end
  print(s)
end
run()
