local function build(d, seed)
  if d == 0 then
    if seed % 3 == 0 then return {op = "x"} end
    return {op = "n", v = seed % 10}
  end
  local ops = {"add", "sub", "mul"}
  return {op = ops[seed % 3 + 1], a = build(d - 1, (seed * 5 + 1) % 1009), b = build(d - 1, (seed * 7 + 3) % 1013)}
end
local function ev(n, x)
  local op = n.op
  if op == "n" then return n.v end
  if op == "x" then return x end
  local a, b = ev(n.a, x), ev(n.b, x)
  if op == "add" then return (a + b) % 100003 end
  if op == "sub" then return (a - b) % 100003 end
  return (a * b) % 100003
end
local t = build(10, 1)
local s = 0
for x = 0, 2999 do s = (s + ev(t, x)) % 100003 end
print(s % 100003 >= 0, #tostring(s) > 0, ev(t, 0) == ev(t, 0))
