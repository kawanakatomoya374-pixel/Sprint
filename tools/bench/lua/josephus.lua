local function run()
  local s = 0
  for r = 0, 99 do
    local first = {v = 0, next = nil}
    local last = first
    for i = 1, 2999 do local n = {v = i, next = nil}; last.next = n; last = n end
    last.next = first
    local p, left = last, 3000
    while left > 1 do
      for k = 1, 6 + r % 3 do p = p.next end
      p.next = p.next.next
      left = left - 1
    end
    s = s + p.v
  end
  print(s)
end
run()
