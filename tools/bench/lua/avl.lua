local function node(key) return {key = key, left = nil, right = nil, h = 1} end
local function height(n) return n and n.h or 0 end
local function fix(n)
  local a, b = height(n.left), height(n.right)
  n.h = (a > b and a or b) + 1
end
local function rotr(y) local x = y.left; y.left = x.right; x.right = y; fix(y); fix(x); return x end
local function rotl(x) local y = x.right; x.right = y.left; y.left = x; fix(x); fix(y); return y end
local function insert(n, key)
  if n == nil then return node(key) end
  if key < n.key then n.left = insert(n.left, key)
  elseif key > n.key then n.right = insert(n.right, key)
  else return n end
  fix(n)
  local b = height(n.left) - height(n.right)
  if b > 1 then
    if key > n.left.key then n.left = rotl(n.left) end
    return rotr(n)
  end
  if b < -1 then
    if key < n.right.key then n.right = rotr(n.right) end
    return rotl(n)
  end
  return n
end
local s = 0
for r = 0, 9 do
  local root = nil
  for i = 0, 7999 do root = insert(root, (i * 7919 + r) % 10007) end
  for i = 0, 19999 do
    local n, k = root, i % 10007
    while n and n.key ~= k do if k < n.key then n = n.left else n = n.right end end
    if n then s = s + 1 end
  end
  s = s + root.h
end
print(s)
