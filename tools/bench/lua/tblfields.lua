local function run()
  local ps = {}
  for i = 0, 199 do ps[i + 1] = {x = i, y = i * 2, vx = 1, vy = 2, hp = 100, score = 0} end
  for r = 1, 20000 do
    for i = 1, #ps do
      local p = ps[i]
      p.x = p.x + p.vx
      p.y = p.y + p.vy
      if p.x > 500 then p.x = 0; p.score = p.score + 1 end
      if p.hp < 100 then p.hp = p.hp + 1 else p.hp = 50 end
    end
  end
  local s = 0
  for i = 1, #ps do local p = ps[i]; s = s + p.x + p.y + p.score + p.hp end
  print(s)
end
run()
