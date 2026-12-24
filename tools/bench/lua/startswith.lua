local function run()
  local files = {}
  for i = 0, 299 do files[i + 1] = "file" .. i .. "." .. (i % 3 == 0 and "txt" or "png") end
  local s = 0
  for r = 1, 10000 do
    for _, f in ipairs(files) do
      if f:sub(-4) == ".txt" then s = s + 1 end
      if f:sub(1, 5) == "file1" then s = s + 2 end
    end
  end
  print(s)
end
run()
