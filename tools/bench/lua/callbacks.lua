local Bus = {}
Bus.__index = Bus
function Bus:on(name, f)
  if not self.handlers[name] then self.handlers[name] = {} end
  local h = self.handlers[name]
  h[#h + 1] = f
end
function Bus:emit(name, v)
  local hs = self.handlers[name]
  if hs then for i = 1, #hs do hs[i](v) end end
end
local b = setmetatable({handlers = {}}, Bus)
local st = {a = 0, b = 0, c = 0}
b:on("move", function(v) st.a = st.a + v end)
b:on("move", function(v) st.b = st.b + 1 end)
b:on("key", function(v) st.c = st.c + v * 2 end)
local names = {"move", "key", "none"}
for i = 0, 999999 do b:emit(names[i % 3 + 1], i % 5) end
print(st.a, st.b, st.c)
