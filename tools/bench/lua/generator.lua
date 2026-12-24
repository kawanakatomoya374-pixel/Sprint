local function upto(n) return coroutine.wrap(function() for i = 0, n - 1 do coroutine.yield(i) end end) end
local s = 0
for r = 1, 1000 do for v in upto(1000) do s = s + v end end
print(s)
