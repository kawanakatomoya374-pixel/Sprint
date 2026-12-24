local function run()
  local nodes = {}
  for i = 0, 499 do nodes[i] = {id = i, next = {}} end
  for i = 0, 499 do
    local nx = nodes[i].next
    nx[#nx + 1] = nodes[(i * 7 + 1) % 500]
    nx[#nx + 1] = nodes[(i * 3 + 2) % 500]
  end
  local s = 0
  for r = 0, 1499 do
    local seen, work, top = {}, {nodes[r % 500]}, 1
    seen[nodes[r % 500]] = true
    while top > 0 do
      local n = work[top]
      work[top] = nil
      top = top - 1
      s = s + n.id
      for _, m in ipairs(n.next) do
        if not seen[m] then
          seen[m] = true
          top = top + 1
          work[top] = m
        end
      end
    end
  end
  print(s)
end
run()
