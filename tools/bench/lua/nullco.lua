local opts, s = {{a = 1}, {b = 2}, {a = 3, c = 4}, {}}, 0
for i = 0, 3999999 do
  local o = opts[i % 4 + 1]
  s = s + (o.a or 10) + (o.b or 20) + (o.c or o.a or 30)
end
print(s)
