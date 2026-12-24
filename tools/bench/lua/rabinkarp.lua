local byte = string.byte
local function run()
  local text, pat = ("the rain in spain stays mainly in the plain "):rep(20), "mainly in"
  local m, q, hp, pw = #pat, 1000003, 0, 1
  for i = 1, m do hp = (hp * 256 + byte(pat, i)) % q; if i > 1 then pw = pw * 256 % q end end
  local found = 0
  for r = 1, 6000 do
    local h = 0
    for i = 1, m do h = (h * 256 + byte(text, i)) % q end
    for i = 1, #text - m do
      if h == hp then found = found + 1 end
      h = ((h - byte(text, i) * pw % q + q) * 256 + byte(text, i + m)) % q
    end
  end
  print(found)
end
run()
