local function Node(key) return {key=key} end
local function insert(root, key)
  if root == nil then return Node(key) end
  local cur = root
  while true do
    if key < cur.key then
      if cur.left == nil then cur.left = Node(key) break end
      cur = cur.left
    elseif key > cur.key then
      if cur.right == nil then cur.right = Node(key) break end
      cur = cur.right
    else break end
  end
  return root
end
local function depth(n)
  if n == nil then return 0 end
  local a, b = depth(n.left), depth(n.right)
  return 1 + (a > b and a or b)
end
local seed, root = 42, nil
for i = 1, 300000 do
  seed = (seed * 1664525 + 1013904223) % 4294967296
  root = insert(root, seed % 1000003)
end
print(depth(root))
