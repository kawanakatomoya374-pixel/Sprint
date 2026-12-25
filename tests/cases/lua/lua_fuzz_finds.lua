-- programs tools/luarunfuzz.py found
do -- a range that begins below 0 inside a compiled loop: j % 7 of a negative j
  local s, w, n, a = 0, 0, 64, {}
  for i = 0, n do a[i] = 1 end
  local f = function() for rep = 1, 1 do for i = 2, n do for j = -3, n do
    s = s + (a[j + 3] or 0) if j % 7 == 0 then w = w + 1000 + j end
  end end end end f() print(s, w)
  local r = 0 for k = 1, 60 do for j = -k, 5 do r = r + j % 7 + j % 3 * 10 end end print(r)
  local function g(lo) local q = 0 for j = lo, 40 do q = q * 3 % 10007 + j % 11 end return q end
  local h = 0 for i = 1, 300 do h = h + g(i % 3 == 0 and -i or i % 5) end print(h)
end
do -- traces that enter one another in the middle, some values in slots
  local s, n = 0, 64
  local a, b, c, o = {}, {}, {}, {}
  for i = 1, n do a[i] = 0 o[i] = {v = i % 13} end
  local f = function() for rep = 1, 20 do
    for i = 2, #a do for j = 1, i do o[n - j] = {v = s} end end
    for i = -3, n - 1, 3 do
      local e = o[i] if e then s = (s + (e.v or e[1] or 2)) % 100003 e.v = i end
      for j = 5, 12, 3 do if i == 54 then c.x = 1 end end
      c[i - 5] = (s + (b[i] or 7)) % 1009
    end
  end end f() local x = 0 for k, v in pairs(c) do x = x + (type(k) == "number" and k or 7) * v end print(s, x)
end
