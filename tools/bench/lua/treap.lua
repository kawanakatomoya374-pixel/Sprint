local seed = 12345
local function rnd() seed = (seed * 1103515 + 12345) % 1000003; return seed end
local function merge(a, b)
  if a == nil then return b end
  if b == nil then return a end
  if a.pri > b.pri then a.r = merge(a.r, b); return a end
  b.l = merge(a, b.l)
  return b
end
local function split(t, key)
  if t == nil then return nil, nil end
  if t.key < key then
    local a, b = split(t.r, key)
    t.r = a
    return t, b
  end
  local a, b = split(t.l, key)
  t.l = b
  return a, t
end
local root, s = nil, 0
for i = 0, 29999 do
  local k = (i * 7919) % 30011
  local a, b = split(root, k)
  root = merge(merge(a, {key = k, pri = rnd(), l = nil, r = nil}), b)
end
local n = root
while n do s = s + n.key; n = n.l end
n = root
while n do s = s + n.key; n = n.r end
print(s)
