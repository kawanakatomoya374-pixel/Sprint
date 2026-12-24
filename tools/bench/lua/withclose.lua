local Lock = {}
Lock.__index = Lock
function Lock:open() self.depth = self.depth + 1; return self end
function Lock:close() self.depth = self.depth - 1; self.total = self.total + 1 end
local l, s = setmetatable({depth = 0, total = 0}, Lock), 0
for i = 1, 3000000 do
  local h = l:open()
  s = s + h.depth
  h:close()
end
print(s, l.depth, l.total)
