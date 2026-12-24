local LINES = {{1,2,3},{4,5,6},{7,8,9},{1,4,7},{2,5,8},{3,6,9},{1,5,9},{3,5,7}}
local function winner(b, p)
  for _, l in ipairs(LINES) do
    if b[l[1]] == p and b[l[2]] == p and b[l[3]] == p then return true end
  end
  return false
end
local function search(b, p, depth)
  if winner(b, 3 - p) then return depth - 10 end
  if depth == 9 then return 0 end
  local best = -100
  for i = 1, 9 do
    if b[i] == 0 then
      b[i] = p
      local s = -search(b, 3 - p, depth + 1)
      b[i] = 0
      if s > best then best = s end
    end
  end
  return best
end
local b = {0,0,0,0,0,0,0,0,0}
print(search(b, 1, 0))
