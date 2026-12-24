local Heap = {} Heap.__index = Heap
function Heap:push(v)
  local a = self.a
  local i = #a + 1
  a[i] = v
  while i > 1 do
    local p = math.floor(i / 2)
    if a[p] <= a[i] then break end
    a[p], a[i] = a[i], a[p]
    i = p
  end
end
function Heap:pop()
  local a = self.a
  local top = a[1]
  local last = table.remove(a)
  local n = #a
  if n > 0 then
    a[1] = last
    local i = 1
    while true do
      local c = 2 * i
      if c > n then break end
      if c + 1 <= n and a[c + 1] < a[c] then c = c + 1 end
      if a[i] <= a[c] then break end
      a[c], a[i] = a[i], a[c]
      i = c
    end
  end
  return top
end
local function run()
  local h = setmetatable({a = {}}, Heap)
  local seed, s = 1, 0
  for i = 0, 199999 do
    seed = (seed * 16807) % 2147483647
    h:push(seed % 100000)
    if i % 3 == 0 then s = s + h:pop() end
  end
  while #h.a > 0 do s = (s + h:pop()) % 1000000007 end
  print(s)
end
run()
