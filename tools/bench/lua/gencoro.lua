local function producer(n) for i = 0, n - 1 do coroutine.yield(i) end return -1 end
local function run()
  local s = 0
  for r = 1, 1500 do
    local co = coroutine.create(producer)
    local _, v = coroutine.resume(co, 1000)
    while v >= 0 do
      s = s + v
      _, v = coroutine.resume(co)
    end
  end
  print(s)
end
run()
