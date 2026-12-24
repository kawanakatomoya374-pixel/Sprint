local floor = math.floor
local function node(key) return {key = key, next = {}} end
local function run()
  local maxl, head, seed, update = 10, node(-1), 42, {}
  for i = 0, 19999 do
    local key = (i * 7919) % 20011
    local n = head
    for l = maxl, 1, -1 do
      while n.next[l] ~= nil and n.next[l].key < key do n = n.next[l] end
      update[l] = n
    end
    local level = 1
    seed = (seed * 1103 + 377) % 65537
    local bits = seed
    while bits % 2 == 1 and level < maxl do level = level + 1; bits = floor(bits / 2) end
    local x = node(key)
    for l = 1, level do
      x.next[l] = update[l].next[l]
      update[l].next[l] = x
    end
  end
  local s = 0
  for i = 0, 59999 do
    local key, n = (i * 31) % 20011, head
    for l = maxl, 1, -1 do while n.next[l] ~= nil and n.next[l].key < key do n = n.next[l] end end
    n = n.next[1]
    if n ~= nil and n.key == key then s = s + 1 end
  end
  print(s)
end
run()
