local function check(i) if i % 1000 == 999 then error("boom") end return i % 7 end
local function run()
  local s, ec = 0, 0
  for i = 0, 999999 do
    local ok, v = pcall(check, i)
    if ok then s = s + v else ec = ec + 1 end
  end
  print(s, ec)
end
run()
